//! tasks.c - simple task manager
//! License: GPL-3.0-or-later
//----------------------------------------
// Includes and some non-tweakable configuration
//----------------------------------------
#define SRC_VERSION "v1.0" /* Version of app */
#define TSTAMP_LEN 4/*year*/+2/*month*/+2/*day*/+1/*-*/+2/*hour*/+2/*minute*/+2/*second*/+1/*tz sign*/+2/*tz hour*/+2/*tz minute*/
#include "cbuild.h"
#include "time.h"
#include "ts-highlight-print.h"
//----------------------------------------
// Config
//----------------------------------------
#define DEFAULT_PRIORITY 50
#define DEFAULT_TASK_DIR "./tasks"
#define TABSIZE 2
//----------------------------------------
// Small header part
//----------------------------------------
// TODO: Take theme from here, clean it a bit (maybe do something with struct color_t) and then make it into separate header. It is useful to have a theme in a file from which I can copy it.
typedef struct task_t {
	struct {
		uint16_t year; // 2**16 years is probably enough ;)
		uint8_t month;
		uint8_t day;
		uint8_t hour;
		uint8_t minute;
		uint8_t second;
	} ts;
	struct {
		enum {
			TZ_PLUS,
			TZ_MINUS,
			TZ_SIGNS_COUNT,
		} sign;
		uint8_t hour;
		uint8_t minute;
	} tz;
	uint64_t priority;
	enum {
		ST_OPEN,
		ST_CLOSED,
		ST_HOLD,
		ST_STATES_COUNT,
	} state;
	struct taglist_t {
		cbuild_sv_t* data; // This owns memory, so leaks it. I do not care as it is static.
		size_t size;
		size_t capacity;
	} tags;
	cbuild_sv_t header; // This owns memory, so leaks it. I do not care as it is static.
} task_t;
typedef struct {
	task_t* data;
	size_t size;
	size_t capacity;
} tasks_t;
const char* TZ_SIGNS[TZ_SIGNS_COUNT] = {
	[TZ_PLUS] = "+",
	[TZ_MINUS] =  "-",
};
const char* ST_STATES[ST_STATES_COUNT] = {
	[ST_OPEN] = "O",
	[ST_CLOSED] = "C",
	[ST_HOLD] = "H",
};
enum {
	THEME_FG0,
	THEME_FG1,
	THEME_FG2,
	THEME_FG3,
	THEME_FG4,
	THEME_BG0,
	THEME_BG1,
	THEME_BG2,
	THEME_BG3,
	THEME_BG4,
	THEME_RED,
	THEME_GREEN,
	THEME_YELLOW,
	THEME_BLUE,
	THEME_PURPLE,
	THEME_AQUA,
	THEME_ORANGE,
	THEME_NEUTRAL_RED,
	THEME_NEUTRAL_GREEN,
	THEME_NEUTRAL_YELLOW,
	THEME_NEUTRAL_BLUE,
	THEME_NEUTRAL_PURPLE,
	THEME_NEUTRAL_AQUA,
	THEME_NEUTRAL_ORANGE,
	THEME_LIGHT_RED,
	THEME_LIGHT_GREEN,
	THEME_LIGHT_YELLOW,
	THEME_LIGHT_BLUE,
	THEME_LIGHT_PURPLE,
	THEME_LIGHT_AQUA,
	THEME_LIGHT_ORANGE,
	THEME_FADED_RED,
	THEME_FADED_GREEN,
	THEME_FADED_YELLOW,
	THEME_FADED_BLUE,
	THEME_FADED_PURPLE,
	THEME_FADED_AQUA,
	THEME_FADED_ORANGE,
	THEME_NUM_COLORS,
};
struct color_t { // This must be exactly same as 'struct tshl_color_t'
	uint8_t r;
	uint8_t g;
	uint8_t b;
};
struct theme_t {
	tshl_theme_t tshl;
	struct color_t colors[THEME_NUM_COLORS];
};
//----------------------------------------
// Configuration
//----------------------------------------
// This need to load tree-sitter language from parser. In general you should
// only modify first line to point to your installation directory for parsers.
// Currently it points to default directory used by NeoVim (as parsers are
// compatible).
const char* get_tscfg_dir() {
	const char* local_share = getenv("XDG_DATA_HOME");		
	if (local_share == NULL) {
		local_share = cbuild_temp_sprintf("%s/.local/share", getenv("HOME"));
	}
	const char* tscfg_dir = cbuild_temp_sprintf("%s//nvim/site", local_share);
	if (!cbuild_dir_check(tscfg_dir)) {
		const char* config = getenv("XDG_CONFIG_HOME");		
		if (config == NULL) {
			config = cbuild_temp_sprintf("%s/.config", getenv("HOME"));
		}
		tscfg_dir = cbuild_temp_sprintf("%s/tasks.run", config);
	}
	return tscfg_dir;
}
TSLanguage* load_parser(cbuild_sv_t language) {
	const char* lib = cbuild_temp_sprintf("%s/parser/"CBuildSVFmt".so",
		get_tscfg_dir(), CBuildSVArg(language));
	void* handle = dlopen(lib, RTLD_LAZY);
	if (handle == NULL) return NULL;
	TSLanguage* (*fn)(void) = dlsym(handle, cbuild_temp_sprintf("tree_sitter_"CBuildSVFmt, CBuildSVArg(language)));
	if (fn == NULL) return NULL;
	return fn();
}
// This need to return directory for queries (directory where '.scm' files are
// placed for that specific language). Currently it points to default directory
// used by NeoVim (as parsers are compatible).
const char* get_query_dir(cbuild_sv_t language) {
	return cbuild_temp_sprintf("%s/queries/"CBuildSVFmt, get_tscfg_dir(),CBuildSVArg(language));
}
#pragma region Theme (struct theme THEME;)
// TODO: Add some simpler way to define colors, maybe via macro?
#define GruvboxBG0           { .r = 0x28, .g = 0x28, .b = 0x28 }
#define GruvboxBG1           { .r = 0x3C, .g = 0x38, .b = 0x36 }
#define GruvboxBG2           { .r = 0x50, .g = 0x49, .b = 0x45 }
#define GruvboxBG3           { .r = 0x66, .g = 0x5C, .b = 0x54 }
#define GruvboxBG4           { .r = 0x7C, .g = 0x6F, .b = 0x64 }
#define GruvboxFG1           { .r = 0xEB, .g = 0xDB, .b = 0xB2 }
#define GruvboxFG0           { .r = 0xFB, .g = 0xF1, .b = 0xC7 }
#define GruvboxFG2           { .r = 0xD5, .g = 0xC4, .b = 0xA1 }
#define GruvboxFG3           { .r = 0xBD, .g = 0xAE, .b = 0x93 }
#define GruvboxFG4           { .r = 0xA8, .g = 0x99, .b = 0x84 }
#define GruvboxRed           { .r = 0xCC, .g = 0x24, .b = 0x1D }
#define GruvboxGreen         { .r = 0xB8, .g = 0xBB, .b = 0x26 }
#define GruvboxYellow        { .r = 0xFA, .g = 0xBD, .b = 0x2F }
#define GruvboxBlue          { .r = 0x83, .g = 0xA5, .b = 0x98 }
#define GruvboxPurple        { .r = 0xD3, .g = 0x86, .b = 0x9B }
#define GruvboxAqua          { .r = 0x68, .g = 0x9D, .b = 0x6A }
#define GruvboxOrange        { .r = 0xFE, .g = 0x80, .b = 0x19 }
#define GruvboxNeutralRed    { .r = 0xCC, .g = 0x24, .b = 0x1D }
#define GruvboxNeutralGreen  { .r = 0x98, .g = 0x97, .b = 0x1A }
#define GruvboxNeutralYellow { .r = 0xD7, .g = 0x99, .b = 0x21 }
#define GruvboxNeutralBlue   { .r = 0x45, .g = 0x85, .b = 0x88 }
#define GruvboxNeutralPurple { .r = 0xB1, .g = 0x62, .b = 0x86 }
#define GruvboxNeutralAqua   { .r = 0x68, .g = 0x9D, .b = 0x6A }
#define GruvboxNeutralOrange { .r = 0xD6, .g = 0x5D, .b = 0x0E }
#define GruvboxLightRed      { .r = 0xFB, .g = 0x24, .b = 0x1D }
#define GruvboxLightGreen    { .r = 0xB8, .g = 0xBB, .b = 0x26 }
#define GruvboxLightYellow   { .r = 0xFA, .g = 0xBD, .b = 0x2F }
#define GruvboxLightBlue     { .r = 0x83, .g = 0xA5, .b = 0x98 }
#define GruvboxLightPurple   { .r = 0xD3, .g = 0x86, .b = 0x9B }
#define GruvboxLightAqua     { .r = 0x8E, .g = 0xC0, .b = 0x7C }
#define GruvboxLightOrange   { .r = 0xFE, .g = 0x80, .b = 0x19 }
#define GruvboxFadedRed      { .r = 0x9D, .g = 0x00, .b = 0x06 }
#define GruvboxFadedGreen    { .r = 0x79, .g = 0x74, .b = 0x0E }
#define GruvboxFadedYellow   { .r = 0xB5, .g = 0x76, .b = 0x14 }
#define GruvboxFadedBlue     { .r = 0x07, .g = 0x66, .b = 0x78 }
#define GruvboxFadedPurple   { .r = 0x8F, .g = 0x3F, .b = 0x71 }
#define GruvboxFadedAqua     { .r = 0x42, .g = 0x7B, .b = 0x58 }
#define GruvboxFadedOrange   { .r = 0xAF, .g = 0x3A, .b = 0x03 }
#define GruvboxDarkRed       { .r = 0x72, .g = 0x25, .b = 0x29 }
#define GruvboxDarkGreen     { .r = 0x62, .g = 0x69, .b = 0x3E }
#define GruvboxDarkAqua      { .r = 0x49, .g = 0x50, .b = 0x3B }
#define GruvboxGray          { .r = 0x92, .g = 0x83, .b = 0x74 }
struct theme_t THEME = {
	.tshl = {
		[TSHL_DEFAULT] = {
			.fg = GruvboxFG1,
		},
		[TSHL_VARIABLE] = {
			.fg = GruvboxFG1,
		},
		[TSHL_VARIABLE_BUILTIN] = {
			.fg = GruvboxOrange,
		},
		[TSHL_VARIABLE_PARAMETER] = {
			.fg = GruvboxBlue,
		},
		[TSHL_VARIABLE_PARAMETER_BUILTIN] = {
			.fg = GruvboxOrange,
		},
		[TSHL_VARIABLE_MEMBER] = {
			.fg = GruvboxBlue,
		},
		[TSHL_CONSTANT] = {
			.fg = GruvboxPurple,
		},
		[TSHL_CONSTANT_BUILTIN] = {
			.fg = GruvboxOrange,
		},
		[TSHL_CONSTANT_MACRO] = {
			.fg = GruvboxAqua,
		},
		[TSHL_MODULE] = {
			.fg = GruvboxFG1,
		},
		[TSHL_MODULE_BUILTIN] = {
			.fg = GruvboxOrange,
		},
		[TSHL_LABEL] = {
			.fg = GruvboxRed,
		},
		[TSHL_STRING] = {
			.fg = GruvboxGreen,
			.italic = TSHL_THEME_TRUE,
		},
		[TSHL_STRING_DOCUMENTATION] = {
			.fg = GruvboxGreen,
			.italic = TSHL_THEME_TRUE,
		},
		[TSHL_STRING_REGEXP] = {
			.fg = GruvboxGreen,
			.italic = TSHL_THEME_TRUE,
		},
		[TSHL_STRING_ESCAPE] = {
			.fg = GruvboxOrange,
		},
		[TSHL_STRING_SPECIAL] = {
			.fg = GruvboxOrange,
		},
		[TSHL_STRING_SPECIAL_SYMBOL] = {
			.fg = GruvboxBlue,
		},
		[TSHL_STRING_SPECIAL_PATH] = {
			.fg = GruvboxBlue,
			.underline = TSHL_THEME_TRUE,
		},
		[TSHL_STRING_SPECIAL_URL] = {
			.fg = GruvboxBlue,
			.underline = TSHL_THEME_TRUE,
		},
		[TSHL_CHARACTER] = {
			.fg = GruvboxPurple,
		},
		[TSHL_CHARACTER_SPECIAL] = {
			.fg = GruvboxOrange,
		},
		[TSHL_BOOLEAN] = {
			.fg = GruvboxPurple,
		},
		[TSHL_NUMBER] = {
			.fg = GruvboxPurple,
		},
		[TSHL_NUMBER_FLOAT] = {
			.fg = GruvboxPurple,
		},
		[TSHL_TYPE] = {
			.fg = GruvboxYellow,
		},
		[TSHL_TYPE_BUILTIN] = {
			.fg = GruvboxYellow,
		},
		[TSHL_TYPE_DEFINITION] = {
			.fg = GruvboxYellow,
		},
		[TSHL_ATTRIBUTE] = {
			.fg = GruvboxAqua,
		},
		[TSHL_ATTRIBUTE_BUILTIN] = {
			.fg = GruvboxOrange,
		},
		[TSHL_PROPERTY] = {
			.fg = GruvboxBlue,
		},
		[TSHL_FUNCTION] = {
			.fg = GruvboxGreen,
			.bold = TSHL_THEME_TRUE,
		},
		[TSHL_FUNCTION_BUILTIN] = {
			.fg = GruvboxOrange,
		},
		[TSHL_FUNCTION_CALL] = {
			.fg = GruvboxGreen,
			.bold = TSHL_THEME_TRUE,
		},
		[TSHL_FUNCTION_MACRO] = {
			.fg = GruvboxAqua,
		},
		[TSHL_FUNCTION_METHOD] = {
			.fg = GruvboxGreen,
			.bold = TSHL_THEME_TRUE,
		},
		[TSHL_FUNCTION_METHOD_CALL] = {
			.fg = GruvboxGreen,
			.bold = TSHL_THEME_TRUE,
		},
		[TSHL_CONSTRUCTOR] = {
			.fg = GruvboxOrange,
		},
		[TSHL_OPERATOR] = {
			.fg = GruvboxOrange,
		},
		[TSHL_KEYWORD] = {
			.fg = GruvboxRed,
		},
		[TSHL_KEYWORD_COROUTINE] = {
			.fg = GruvboxRed,
		},
		[TSHL_KEYWORD_FUNCTION] = {
			.fg = GruvboxRed,
		},
		[TSHL_KEYWORD_OPERATOR] = {
			.fg = GruvboxRed,
		},
		[TSHL_KEYWORD_IMPORT] = {
			.fg = GruvboxAqua,
		},
		[TSHL_KEYWORD_TYPE] = {
			.fg = GruvboxRed,
		},
		[TSHL_KEYWORD_MODIFIER] = {
			.fg = GruvboxRed,
		},
		[TSHL_KEYWORD_REPEAT] = {
			.fg = GruvboxRed,
		},
		[TSHL_KEYWORD_RETURN] = {
			.fg = GruvboxRed,
		},
		[TSHL_KEYWORD_DEBUG] = {
			.fg = GruvboxOrange,
		},
		[TSHL_KEYWORD_EXCEPTION] = {
			.fg = GruvboxRed,
		},
		[TSHL_KEYWORD_CONDITIONAL] = {
			.fg = GruvboxRed,
		},
		[TSHL_KEYWORD_CONDITIONAL_TERNARY] = {
			.fg = GruvboxRed,
		},
		[TSHL_KEYWORD_DIRECTIVE] = {
			.fg = GruvboxAqua,
		},
		[TSHL_KEYWORD_DIRECTIVE_DEFINE] = {
			.fg = GruvboxAqua,
		},
		[TSHL_PUNCTUATION_DELIMITER] = {
			.fg = GruvboxOrange,
		},
		[TSHL_PUNCTUATION_BRACKET] = {
			.fg = GruvboxOrange,
		},
		[TSHL_PUNCTUATION_SPECIAL] = {
			.fg = GruvboxOrange,
		},
		[TSHL_COMMENT] = {
			.fg = GruvboxGray,
			.italic = TSHL_THEME_TRUE,
		},
		[TSHL_COMMENT_DOCUMENTATION] = {
			.fg = GruvboxGray,
			.italic = TSHL_THEME_TRUE,
		},
		[TSHL_COMMENT_ERROR] = {
			.fg = GruvboxBG0,
			.bg = GruvboxRed,
			.hasbg = true,
		},
		[TSHL_COMMENT_WARNING] = {
			.fg = GruvboxRed,
			.bold = TSHL_THEME_TRUE,
		},
		[TSHL_COMMENT_TODO] = {
			.fg = GruvboxBG0,
			.bg = GruvboxYellow,
			.hasbg = true,
			.bold = TSHL_THEME_TRUE,
			.italic = TSHL_THEME_TRUE,
		},
		[TSHL_COMMENT_NOTE] = {
			.fg = GruvboxOrange,
		},
		[TSHL_MARKUP_STRONG] = {
			.bold = TSHL_THEME_TRUE,
			.nofg = true,
		},
		[TSHL_MARKUP_ITALIC] = {
			.italic = TSHL_THEME_TRUE,
			.nofg = true,
		},
		[TSHL_MARKUP_STRIKETHROUGH] = {
			.strikethrough = TSHL_THEME_TRUE,
			.nofg = true,
		},
		[TSHL_MARKUP_UNDERLINE] = {
			.underline = TSHL_THEME_TRUE,
			.nofg = true,
		},
		[TSHL_MARKUP_HEADING] = {
			.fg = GruvboxGreen,
			.bold = TSHL_THEME_TRUE,
		},
		[TSHL_MARKUP_HEADING_1] = {
			.fg = GruvboxGreen,
			.bold = TSHL_THEME_TRUE,
		},
		[TSHL_MARKUP_HEADING_2] = {
			.fg = GruvboxGreen,
			.bold = TSHL_THEME_TRUE,
		},
		[TSHL_MARKUP_HEADING_3] = {
			.fg = GruvboxGreen,
			.bold = TSHL_THEME_TRUE,
		},
		[TSHL_MARKUP_HEADING_4] = {
			.fg = GruvboxGreen,
			.bold = TSHL_THEME_TRUE,
		},
		[TSHL_MARKUP_HEADING_5] = {
			.fg = GruvboxGreen,
			.bold = TSHL_THEME_TRUE,
		},
		[TSHL_MARKUP_HEADING_6] = {
			.fg = GruvboxGreen,
			.bold = TSHL_THEME_TRUE,
		},
		[TSHL_MARKUP_QUOTE] = {
			.nofg = true,
		},
		[TSHL_MARKUP_MATH] = {
			.fg = GruvboxOrange,
		},
		[TSHL_MARKUP_LINK] = {
			.fg = GruvboxBlue,
			.underline = TSHL_THEME_TRUE,
		},
		[TSHL_MARKUP_LINK_LABEL] = {
			.fg = GruvboxOrange,
		},
		[TSHL_MARKUP_LINK_URL] = {
			.fg = GruvboxBlue,
			.underline = TSHL_THEME_TRUE,
		},
		[TSHL_MARKUP_RAW] = {
			.fg = GruvboxGreen,
			.italic = TSHL_THEME_TRUE,
		},
		[TSHL_MARKUP_RAW_BLOCK] = {
			.fg = GruvboxGreen,
			.italic = TSHL_THEME_TRUE,
		},
		[TSHL_MARKUP_LIST] = {
			.fg = GruvboxOrange,
		},
		[TSHL_MARKUP_LIST_CHECKED] = {
			.fg = GruvboxGreen,
		},
		[TSHL_MARKUP_LIST_UNCHECKED] = {
			.fg = GruvboxGray,
		},
		[TSHL_DIFF_PLUS] = {
			.bg = GruvboxDarkGreen,
			.hasbg = true,
			.nofg = true,
		},
		[TSHL_DIFF_MINUS] = {
			.bg = GruvboxDarkRed,
			.hasbg = true,
			.nofg = true,
		},
		[TSHL_DIFF_DELTA] = {
			.bg = GruvboxDarkAqua,
			.hasbg = true,
			.nofg = true,
		},
		[TSHL_TAG] = {
			.fg = GruvboxOrange,
		},
		[TSHL_TAG_BUILTIN] = {
			.fg = GruvboxOrange,
		},
		[TSHL_TAG_ATTRIBUTE] = {
			.fg = GruvboxBlue,
		},
		[TSHL_TAG_DELIMITER] = {
			.fg = GruvboxOrange,
		},
	},
	.colors = {
		[THEME_FG0]            = GruvboxFG0,
		[THEME_FG1]            = GruvboxFG1,
		[THEME_FG2]            = GruvboxFG2,
		[THEME_FG3]            = GruvboxFG3,
		[THEME_FG4]            = GruvboxFG4,
		[THEME_BG0]            = GruvboxBG0,
		[THEME_BG1]            = GruvboxBG1,
		[THEME_BG2]            = GruvboxBG2,
		[THEME_BG3]            = GruvboxBG3,
		[THEME_BG4]            = GruvboxBG4,
		[THEME_RED]            = GruvboxRed,
		[THEME_GREEN]          = GruvboxGreen,
		[THEME_YELLOW]         = GruvboxYellow,
		[THEME_BLUE]           = GruvboxBlue,
		[THEME_PURPLE]         = GruvboxPurple,
		[THEME_AQUA]           = GruvboxAqua,
		[THEME_ORANGE]         = GruvboxOrange,
		[THEME_NEUTRAL_RED]    = GruvboxNeutralRed,
		[THEME_NEUTRAL_GREEN]  = GruvboxNeutralGreen,
		[THEME_NEUTRAL_YELLOW] = GruvboxNeutralYellow,
		[THEME_NEUTRAL_BLUE]   = GruvboxNeutralBlue,
		[THEME_NEUTRAL_PURPLE] = GruvboxNeutralPurple,
		[THEME_NEUTRAL_AQUA]   = GruvboxNeutralAqua,
		[THEME_NEUTRAL_ORANGE] = GruvboxNeutralOrange,
		[THEME_LIGHT_RED]      = GruvboxLightRed,
		[THEME_LIGHT_GREEN]    = GruvboxLightGreen,
		[THEME_LIGHT_YELLOW]   = GruvboxLightYellow,
		[THEME_LIGHT_BLUE]     = GruvboxLightBlue,
		[THEME_LIGHT_PURPLE]   = GruvboxLightPurple,
		[THEME_LIGHT_AQUA]     = GruvboxLightAqua,
		[THEME_LIGHT_ORANGE]   = GruvboxLightOrange,
		[THEME_FADED_RED]      = GruvboxFadedRed,
		[THEME_FADED_GREEN]    = GruvboxFadedGreen,
		[THEME_FADED_YELLOW]   = GruvboxFadedYellow,
		[THEME_FADED_BLUE]     = GruvboxFadedBlue,
		[THEME_FADED_PURPLE]   = GruvboxFadedPurple,
		[THEME_FADED_AQUA]     = GruvboxFadedAqua,
		[THEME_FADED_ORANGE]   = GruvboxFadedOrange,
	},
};
#pragma endregion
//----------------------------------------
// Helpers
//----------------------------------------
cbuild_sv_t cbuild_sv_memdup(cbuild_sv_t sv) {
	void* d = malloc(sv.size);
	memcpy(d, sv.data, sv.size);
	sv.data = d;
	return sv;
}
static inline bool has_color(void) {
	if (cbuild_flag_get_flag("no-color")) return false;
	if (cbuild_flag_get_flag("color")) return true;
	const char* nocolor_env = getenv("NO_COLOR");
	if (nocolor_env && nocolor_env[0] != '\0') return false;
	if (isatty(STDOUT_FILENO) == 0) return false;
	// NOTE: Probably here we should check for $TERM. But it is a mess and I does
	// not want to just check for presence of xterm. So, I need to parse termcap,
	// and it is more complex than I want to write here.
	return true;
}
static inline void color(struct color_t c) {
	if (!has_color()) return;
	printf(CBUILD_TERM_FG24dyn, c.r, c.g, c.b);
}
static inline void nocolor(void) {
	if (!has_color()) return;
	struct color_t c = THEME.colors[THEME_FG1];
	color(c);
}
static inline const char* task_uid(const task_t* t) {
	return cbuild_temp_sprintf("%04u%02u%02u-%02u%02u%02u%s%02u%02u",
		t->ts.year, t->ts.month, t->ts.day,
		t->ts.hour, t->ts.minute, t->ts.second,
		TZ_SIGNS[t->tz.sign], t->tz.hour, t->tz.minute);
}
static inline const char* shell_escape(const char* msg) {
	cbuild_sb_t buff = {0};
	for (const char* c = msg; *c; c++) {
		if (*c == '\\' || *c == '\"' || *c == '$' || *c == '`' || *c == '!' || *c == '~') {
			cbuild_da_append(&buff, '\\');
		}
		cbuild_da_append(&buff, *c);
	}
	const char* ret = cbuild_sv_to_cstr_temp(cbuild_sb_to_sv(buff));
	cbuild_da_clear(&buff);
	return ret;
}
bool sv_is_num(cbuild_sv_t* sv) {
	cbuild_span_foreach(sv, c) if (!isdigit(*c)) return false;
	return true;
}
uint64_t sv_as_num(cbuild_sv_t* sv) {
	uint64_t val = 0;
	cbuild_span_foreach(sv, c) val = (val * 10 + (uint64_t)(*c - '0'));
	return val;
}
//----------------------------------------
// Parse tasks
//----------------------------------------
#pragma region Parser (bool task_walker(cbuild_dir_walk_func_args_t);)
// TODO: Somehow log parsing error ;)
struct task_walker_ctx_t {
	const char* base;
	tasks_t* tasks;
};
bool task_walker(cbuild_dir_walk_func_args_t args) {
	struct task_walker_ctx_t* ctx = args.context;
	cbuild_sv_t base = cbuild_sv_from_cstr(ctx->base);
	cbuild_sv_t path = cbuild_sv_from_cstr(args.path);
	if (cbuild_sv_prefix(base, path)) return true;
	if (cbuild_sv_cmp(base, path) == 0) return true;
	if (args.type_res != CBUILD_FTYPE_DIRECTORY) return true;
	// We do not want to enter into directories.
	*args.result = CBUILD_DIR_WALK_NO_ENTER;
	const char* name_cstr = cbuild_path_name(args.path);
	cbuild_sv_t name = cbuild_sv_from_cstr(name_cstr);
	task_t t = {0};
	// Parse timestamp. We have some function in libc to help with this, but all
	// of them return wrong integer, expect NULL-terminated string and are
	// annoying to use. Also, we can expect digits to be an ASCII ;)
	// Hopefully compilers are smart enough to optimize small constant loops.
	{
		cbuild_sv_t sv = cbuild_sv_chop(&name, 4);
		if (sv.size < 4) return true;
		for (size_t i = 0; i < sv.size; i++) if (!isdigit(sv.data[i])) return true;
		for (size_t i = 0; i < sv.size; i++) {
			t.ts.year = (uint16_t)(t.ts.year * 10 + (sv.data[i] - '0'));
		}
	}
	{
		cbuild_sv_t sv = cbuild_sv_chop(&name, 2);
		if (sv.size < 2) return true;
		for (size_t i = 0; i < sv.size; i++) if (!isdigit(sv.data[i])) return true;
		for (size_t i = 0; i < sv.size; i++) {
			t.ts.month = (uint8_t)(t.ts.month * 10 + (sv.data[i] - '0'));
		}
	}
	{
		cbuild_sv_t sv = cbuild_sv_chop(&name, 2);
		if (sv.size < 2) return true;
		for (size_t i = 0; i < sv.size; i++) if (!isdigit(sv.data[i])) return true;
		for (size_t i = 0; i < sv.size; i++) {
			t.ts.day = (uint8_t)(t.ts.day * 10 + (sv.data[i] - '0'));
		}
	}
	{
		cbuild_sv_t sv = cbuild_sv_chop(&name, 1);
		if (sv.size < 1) return true;
		if (sv.data[0] != '-') return true;
	}
	{
		cbuild_sv_t sv = cbuild_sv_chop(&name, 2);
		if (sv.size < 2) return true;
		for (size_t i = 0; i < sv.size; i++) if (!isdigit(sv.data[i])) return true;
		for (size_t i = 0; i < sv.size; i++) {
			t.ts.hour = (uint8_t)(t.ts.hour * 10 + (sv.data[i] - '0'));
		}
	}
	{
		cbuild_sv_t sv = cbuild_sv_chop(&name, 2);
		if (sv.size < 2) return true;
		for (size_t i = 0; i < sv.size; i++) if (!isdigit(sv.data[i])) return true;
		for (size_t i = 0; i < sv.size; i++) {
			t.ts.minute = (uint8_t)(t.ts.minute * 10 + (sv.data[i] - '0'));
		}
	}
	{
		cbuild_sv_t sv = cbuild_sv_chop(&name, 2);
		if (sv.size < 2) return true;
		for (size_t i = 0; i < sv.size; i++) if (!isdigit(sv.data[i])) return true;
		for (size_t i = 0; i < sv.size; i++) {
			t.ts.second = (uint8_t)(t.ts.second * 10 + (sv.data[i] - '0'));
		}
	}
	{
		cbuild_sv_t sv = cbuild_sv_chop(&name, 1);
		if (sv.size < 1) return true;
		if (sv.data[0] == '+') t.tz.sign = TZ_PLUS;
		else if (sv.data[0] == '-') t.tz.sign = TZ_MINUS;
		else return true;
	}
	{
		cbuild_sv_t sv = cbuild_sv_chop(&name, 2);
		if (sv.size < 2) return true;
		for (size_t i = 0; i < sv.size; i++) if (!isdigit(sv.data[i])) return true;
		for (size_t i = 0; i < sv.size; i++) {
			t.tz.hour = (uint8_t)(t.tz.hour * 10 + (sv.data[i] - '0'));
		}
	}
	{
		cbuild_sv_t sv = cbuild_sv_chop(&name, 2);
		if (sv.size < 2) return true;
		for (size_t i = 0; i < sv.size; i++) if (!isdigit(sv.data[i])) return true;
		for (size_t i = 0; i < sv.size; i++) {
			t.tz.minute = (uint8_t)(t.tz.minute * 10 + (sv.data[i] - '0'));
		}
	}
	{
		cbuild_sb_t file_sb = {0};
		const char* task_file = cbuild_temp_sprintf("%s/task.md", args.path);
		if (!cbuild_file_check(task_file)) return true;
		if (!cbuild_file_read(task_file, &file_sb)) return true;
		cbuild_sv_t file = cbuild_sb_to_sv(file_sb);
		enum {
			FIRST,
			PARSE,
			TAGS_LONG_ARR,
			HEADER,
		} state = FIRST;
		// NOTE: 'defer' would have helped here.
		while (file.size > 0) {
			cbuild_sv_t line = cbuild_sv_chop_by_delim(&file, '\n');
			cbuild_sv_trim(&line);
			if (state == FIRST) {
				if (cbuild_sv_cmp(line, cbuild_sv_from_lit("---")) != 0) goto error;
				state = PARSE;
				continue;
			} else {
				if (cbuild_sv_cmp(line, cbuild_sv_from_lit("---")) == 0) {
					state = HEADER;
					continue;
				}
			}
			if (state == TAGS_LONG_ARR && line.data[0] != '-') state = PARSE;
			if (state == PARSE) {
				line = cbuild_sv_chop_by_delim(&line, '#');
				if (line.data[0] == '-') continue; // Skip if this is an unknown array.
				cbuild_sv_t key = cbuild_sv_chop_by_delim(&line, ':');
				cbuild_sv_trim(&key);
				cbuild_sv_trim(&line);
				if (cbuild_sv_cmp(key, cbuild_sv_from_lit("priority")) == 0) {
					for (size_t i = 0; i < line.size; i++) if (!isdigit(line.data[i])) goto error;
					for (size_t i = 0; i < line.size; i++) {
						t.priority = t.priority * 10 + (uint64_t)(line.data[i] - '0');
					}
				} else if (cbuild_sv_cmp(key, cbuild_sv_from_lit("status")) == 0) {
					// TODO: More different variants
					if (cbuild_sv_cmp(line, cbuild_sv_from_lit("open")) == 0) {
						t.state = ST_OPEN;
					} else if (cbuild_sv_cmp(line, cbuild_sv_from_lit("closed")) == 0) {
						t.state = ST_CLOSED;
					} else if (cbuild_sv_cmp(line, cbuild_sv_from_lit("hold")) == 0) {
						t.state = ST_HOLD;
					} else {
						goto error;
					}
				} else if (cbuild_sv_cmp(key, cbuild_sv_from_lit("tags")) == 0) {
					if (line.data[0] == '[') {
						cbuild_sv_chop(&line, 1);
						bool end = false;
						while(line.size > 0 && !end) {
							cbuild_sv_t tag = cbuild_sv_chop_by_delim(&line, ',');
							if (*cbuild_span_last(&tag) == ']') {
								tag.size--;
								end = true;
							}
							cbuild_sv_trim(&tag);
							cbuild_sv_t tagc = cbuild_sv_memdup(tag);
							cbuild_da_append(&t.tags, tagc);
							cbuild_sv_trim(&line);
						}
					} else {
						state = TAGS_LONG_ARR;
					}
				}
			} else if (state == TAGS_LONG_ARR) {
				// NOTE: Code checks for '-' before, so if execution is here is definitely a '-'.
				cbuild_sv_chop(&line, 1);
				cbuild_sv_trim(&line);
				cbuild_sv_t tagc = cbuild_sv_memdup(line);
				cbuild_da_append(&t.tags, tagc);
			} else if (state == HEADER) {
				if (line.size != 0) {
					if (line.data[0] != '#') goto error;
					cbuild_sv_chop(&line, 1);
					cbuild_sv_trim(&line);
					t.header = cbuild_sv_memdup(line);
					break;
				}
			}
		}
		goto success;
	error:
		if (t.tags.size > 0) {
			cbuild_span_foreach(&t.tags, s) free(s->data);
			cbuild_da_clear(&t.tags);
		}
		cbuild_da_clear(&file_sb);
		free(t.header.data);
		return true;
	success:
		cbuild_da_clear(&file_sb);
	}
	cbuild_da_append(ctx->tasks, t);
	return true;
}
#pragma endregion parser
//----------------------------------------
// Task creation
//----------------------------------------
#pragma region Task creation (bool create_task(const char* base);)
bool create_task(const char* base) {
	time_t timep = time(NULL);
	struct tm gtm = *gmtime(&timep);
	struct tm ltm = *localtime(&timep);
	int tz_hour = ltm.tm_hour - gtm.tm_hour;
	// Some timezones use extra 30 minute offsets. Sadly it could be either be plus
	// or minus 30 minutes (in theory). ANd sometimes this need to be handled...
	int tz_min = ltm.tm_min - gtm.tm_min;
	if (tz_hour > 0 && tz_min < 0) {
		tz_hour--;
		tz_min = 0 - tz_min;
	} else if (tz_hour < 0 && tz_min > 0) {
		tz_hour++;
		tz_min = 0 - tz_min;
	}
	const char* timestamp = cbuild_temp_sprintf("%04u%02u%02u-%02u%02u%02u%s%02u%02u",
		gtm.tm_year + 1900, gtm.tm_mon + 1, gtm.tm_mday,
		gtm.tm_hour, gtm.tm_min, gtm.tm_sec,
		tz_hour < 0 || tz_min < 0 ? TZ_SIGNS[TZ_MINUS] : TZ_SIGNS[TZ_PLUS],
		(uint32_t)tz_hour, (uint32_t)tz_min);
	if (!cbuild_dir_create(cbuild_temp_sprintf("%s/%s", base, timestamp))) return false;
	cbuild_sb_t template = {0};
	uint64_t priority = DEFAULT_PRIORITY;
	if (cbuild_flag_get_flag("priority")) {
		priority = (uint64_t)atoll(cbuild_flag_get_flag("priority")->data[0]);
	}
	cbuild_sb_append_cstr(&template, "---\n");
	cbuild_sb_appendf(&template, "priority: %"PRIu64"\n", priority);
	cbuild_sb_append_cstr(&template, "status: open\n");
	cbuild_arglist_t* tags = cbuild_flag_get_flag("tags");
	if (tags) {
		cbuild_sb_append_cstr(&template, "tags:\n");
		cbuild_span_foreach(tags, tag) {
			cbuild_sb_appendf(&template, "    - %s\n", *tag);
		}
	}
	cbuild_sb_append_cstr(&template, "---\n");
	cbuild_sb_append_cstr(&template, "\n");
	cbuild_sb_append_cstr(&template, "# Title\n");
	cbuild_sb_append_cstr(&template, "\n");
	cbuild_sb_append_cstr(&template, "Description.");
	if (!cbuild_file_write(
			cbuild_temp_sprintf("%s/%s/task.md", base, timestamp), &template)) {
		cbuild_dir_remove(cbuild_temp_sprintf("%s/%s", base, timestamp));
		return false;
	}
	cbuild_da_clear(&template);
	if (getenv("EDITOR")) {
		cbuild_cmd_t editor = {0};
		cbuild_da_append_many(&editor, "sh", "-c");
		cbuild_da_append(&editor, cbuild_temp_sprintf("%s \"%s\"", getenv("EDITOR"),
				shell_escape(cbuild_temp_sprintf("%s/%s/task.md", base, timestamp))));
		if (!cbuild_cmd_run(&editor)) return false;
		cbuild_da_clear(&editor);
	}
	printf("Created task %s\n", timestamp);
	return true;
}
#pragma endregion
//----------------------------------------
// Small DSL used for filtering
//----------------------------------------
#pragma region Filtering DSL (int eval_dsl(task_t* task);)
typedef struct {
	uint64_t* data;
	size_t size;
	size_t capacity;
} dsl_stack_t;
int eval_dsl(task_t* task) {
	cbuild_arglist_t* args = cbuild_flag_get_flag("filter");
	if (args == NULL) return 0;
	dsl_stack_t stack = {0};
	cbuild_sv_t DSL = cbuild_sv_from_cstr(args->data[0]);
	cbuild_sv_t DSLC = DSL;
	#define print_loc(offset)                            \
		do {                                               \
			printf(CBuildSVFmt"\n", CBuildSVArg(DSLC));      \
			size_t limit = DSLC.size - DSL.size - (offset);  \
			if (limit > 0) limit -= 1;                       \
			if (DSL.size > 0) limit -= 1;                    \
			for (size_t i = 0; i < limit; i++) putchar(' '); \
			printf("^\n");                                   \
		} while(0)
	#define ensure(n)                                                                  \
		if (stack.size < (n)) {                                                          \
			cbuild_log_error(                                                              \
				"Filter DSL: Stack underflow during operation '"CBuildSVFmt"' (%zu < %zu).", \
				CBuildSVArg(tok), stack.size, (size_t)(n));                                  \
			print_loc(0);                                                                  \
			return -1;                                                                     \
		}
	// 'tok' must be '&tok'. It is added to show that this macro modify that variables.
	#define numarg(tok)                                                                \
		({                                                                               \
			uint64_t __dsl_numarg_ret = 0;                                                 \
			cbuild_sv_t __dsl_keyword_tok = cbuild_sv_chop_by_delim(tok, '-');             \
			if (!sv_is_num(tok)) {                                                         \
				cbuild_log_error("Filter DSL: '"CBuildSVFmt"' requires a numeric argument.", \
					CBuildSVArg(__dsl_keyword_tok));                                           \
				print_loc((tok)->size - 1);                                                  \
				return -1;                                                                   \
			}                                                                              \
			__dsl_numarg_ret = sv_as_num(tok);                                             \
			*(tok) = __dsl_keyword_tok;                                                    \
			__dsl_numarg_ret;                                                              \
		})
	while (DSL.size > 0) {
		cbuild_sv_trim(&DSL);
		cbuild_sv_t tok = cbuild_sv_chop_by_delim(&DSL, ' ');
		if (cbuild_sv_cmp(tok, cbuild_sv_from_lit("!")) == 0) {
			ensure(1);
			bool val = cbuild_da_pop(&stack);
			cbuild_da_append(&stack, !val);
		} else if (cbuild_sv_cmp(tok, cbuild_sv_from_lit("||")) == 0) {
			ensure(2);
			bool v1 = cbuild_da_pop(&stack);
			bool v2 = cbuild_da_pop(&stack);
			cbuild_da_append(&stack, v2 || v1);
		} else if (cbuild_sv_cmp(tok, cbuild_sv_from_lit("&&")) == 0) {
			ensure(2);
			bool v1 = cbuild_da_pop(&stack);
			bool v2 = cbuild_da_pop(&stack);
			cbuild_da_append(&stack, v2 && v1);
		} else if (cbuild_sv_cmp(tok, cbuild_sv_from_lit("<")) == 0) {
			ensure(2);
			uint64_t v1 = cbuild_da_pop(&stack);
			uint64_t v2 = cbuild_da_pop(&stack);
			cbuild_da_append(&stack, v2 < v1);
		} else if (cbuild_sv_cmp(tok, cbuild_sv_from_lit("<=")) == 0) {
			ensure(2);
			uint64_t v1 = cbuild_da_pop(&stack);
			uint64_t v2 = cbuild_da_pop(&stack);
			cbuild_da_append(&stack, v2 <= v1);
		} else if (cbuild_sv_cmp(tok, cbuild_sv_from_lit("==")) == 0) {
			ensure(2);
			uint64_t v1 = cbuild_da_pop(&stack);
			uint64_t v2 = cbuild_da_pop(&stack);
			cbuild_da_append(&stack, v2 == v1);
		} else if (cbuild_sv_cmp(tok, cbuild_sv_from_lit(">=")) == 0) {
			ensure(2);
			uint64_t v1 = cbuild_da_pop(&stack);
			uint64_t v2 = cbuild_da_pop(&stack);
			cbuild_da_append(&stack, v2 >= v1);
		} else if (cbuild_sv_cmp(tok, cbuild_sv_from_lit(">")) == 0) {
			ensure(2);
			uint64_t v1 = cbuild_da_pop(&stack);
			uint64_t v2 = cbuild_da_pop(&stack);
			cbuild_da_append(&stack, v2 > v1);
		} else if (cbuild_sv_prefix(tok, cbuild_sv_from_lit("dup-"))) {
			uint64_t off = numarg(&tok);
			ensure(off + 1);
			uint64_t val = stack.data[stack.size - off - 1];
			cbuild_da_append(&stack, val);
		} else if (cbuild_sv_prefix(tok, cbuild_sv_from_lit("swap-"))) {
			uint64_t off = numarg(&tok);
			ensure(off + 1);
			uint64_t top = *cbuild_span_last(&stack);
			*cbuild_span_last(&stack) = stack.data[stack.size - off - 1];
			stack.data[stack.size - off - 1] = top;
		} else if (cbuild_sv_cmp(tok, cbuild_sv_from_lit("true")) == 0) {
			cbuild_da_append(&stack, true);
		} else if (cbuild_sv_cmp(tok, cbuild_sv_from_lit("false")) == 0) {
			cbuild_da_append(&stack, false);
		} else if (cbuild_sv_cmp(tok, cbuild_sv_from_lit("priority")) == 0) {
			cbuild_da_append(&stack, task->priority);
		} else if (cbuild_sv_cmp(tok, cbuild_sv_from_lit("status")) == 0) {
			cbuild_da_append(&stack, task->state);
		} else if (cbuild_sv_cmp(tok, cbuild_sv_from_lit("open")) == 0) {
			cbuild_da_append(&stack, ST_OPEN);
		} else if (cbuild_sv_cmp(tok, cbuild_sv_from_lit("closed")) == 0) {
			cbuild_da_append(&stack, ST_CLOSED);
		} else if (cbuild_sv_cmp(tok, cbuild_sv_from_lit("hold")) == 0) {
			cbuild_da_append(&stack, ST_HOLD);
		} else if (cbuild_sv_cmp(tok, cbuild_sv_from_lit("tags")) == 0) {
			cbuild_da_append(&stack, task->tags.size);
		} else if (sv_is_num(&tok)) {
			uint64_t num = sv_as_num(&tok);
			cbuild_da_append(&stack, num);
		} else if (*cbuild_span_first(&tok) == '@') {
			cbuild_sv_chop(&tok, 1);
			bool found = false;
			cbuild_span_foreach(&task->tags, tag) {
				if (cbuild_sv_cmp(tok, *tag) == 0) {
					cbuild_da_append(&stack, true);
					found = true;
				}
			}
			if (found) continue;
			cbuild_da_append(&stack, false);
		} else {
			cbuild_log_error("Filter DSL: Invalid keyword '"CBuildSVFmt"'", CBuildSVArg(tok));
			print_loc(0);
			return -1;
		}
	}
	bool top = false;
	if (stack.size > 0) top = *cbuild_span_last(&stack);
	cbuild_da_clear(&stack);
	#undef ensure
	#undef numarg
	#undef print_loc
	return top == true ? 0 : 1;
}
#pragma endregion
//----------------------------------------
// Task management (mostly callbacks for subcommands and their helpers)
//----------------------------------------
#pragma region Task management (bool print_task(task_t* task); bool cat_task(const char* base, tshl_t* tshl, task_t* task); bool dir_task(const char* base, task_t* task);)
void print_task(const task_t* t) {
	color(THEME.colors[THEME_RED]);
	printf("%04u%02d%02d", t->ts.year, t->ts.month, t->ts.day);
	nocolor();
	printf("-");
	color(THEME.colors[THEME_LIGHT_RED]);
	printf("%02u%02d%02d", t->ts.hour, t->ts.minute, t->ts.second);
	nocolor();
	printf("%s", TZ_SIGNS[t->tz.sign]);
	color(THEME.colors[THEME_FADED_RED]);
	printf("%02u%02u", t->tz.hour, t->tz.minute);
	nocolor();
	color(THEME.colors[THEME_BLUE]);
	printf(" %s ", ST_STATES[t->state]);
	nocolor();
	printf("P");
	color(THEME.colors[THEME_YELLOW]);
	printf("%"PRIu64, t->priority);
	nocolor();
	printf(" TAGS[");
	for (size_t i = 0; i < t->tags.size; i++) {
		printf(CBuildSVFmt, CBuildSVArg(t->tags.data[i]));
		if (i < (t->tags.size - 1)) printf(",");
	}
	printf("]: ");
	color(THEME.colors[THEME_GREEN]);
	if (has_color()) printf(CBUILD_TERM_BOLD);
	printf(CBuildSVFmt, CBuildSVArg(t->header));
	if (has_color()) printf(CBUILD_TERM_RESET);
	nocolor();
	printf("\n");
}
bool cat_task_writechar(char c, void* ctx) {
	CBUILD_UNUSED(ctx);
	return putchar(c) != EOF;
}
bool cat_task_writecstr(const char* str, void* ctx) {
	CBUILD_UNUSED(ctx);
	return printf("%s", str) >= 0;
}
static inline void task_header_short(const task_t* task) {
	printf("Task ");
	color(THEME.colors[THEME_FG4]);
	printf("%s", task_uid(task));
	nocolor();
	printf(":\n");
}
bool cat_task(const char* base, tshl_t* tshl, const task_t* task) {
	const char* path = cbuild_temp_sprintf("%s/%s/task.md", base, task_uid(task));
	task_header_short(task);
	cbuild_sb_t file = {0};
	if (!cbuild_file_read(path, &file)) return false;
	if (has_color()) {
		tshl_metadata_t* meta = tshl_highlight(tshl, cbuild_sb_to_sv(file), cbuild_sv_from_lit("markdown"));
		if (!tshl_meta_to_ansi(meta, cbuild_sb_to_sv(file), THEME.tshl, (tshl_printer_t){
					.writechar = cat_task_writechar,
					.writecstr = cat_task_writecstr,
				})) {
			return 1;
		}
	} else {
		printf(CBuildSBFmt, CBuildSBArg(file));
	}
	cbuild_da_clear(&file);
	return true;
}
bool dir_task_walker(cbuild_dir_walk_func_args_t args) {
	const char* STARTER[] = {"*", "-", "+"}; 
	if (args.level > 0) {
		for (size_t i = 0; i < args.level; i++) for (size_t j = 0; j < TABSIZE; j++) putchar(' ');
		printf("%s ", STARTER[args.level % 3]);
		switch (args.type) {
		case CBUILD_FTYPE_REGULAR:   color(THEME.colors[THEME_FG1]);         break;
		case CBUILD_FTYPE_DIRECTORY: color(THEME.colors[THEME_FADED_GREEN]); break;
		case CBUILD_FTYPE_SYMLINK:   color(THEME.colors[THEME_FADED_BLUE]);  break;
		case CBUILD_FTYPE_OTHER:     color(THEME.colors[THEME_FADED_RED]);   break;
		case CBUILD_FTYPE_MISSING:   CBUILD_UNREACHABLE("dir_task_walker");  break;
		}
		printf("%s", cbuild_path_name(args.path));
		nocolor();
		putchar('\n');
	}	
	return true;
}
bool dir_task(const char* base, const task_t* task) {
	const char* path = cbuild_temp_sprintf("%s/%s", base, task_uid(task));
	task_header_short(task);
	if (!cbuild_dir_walk(path, dir_task_walker)) return false;
	return true;
}
#pragma endregion
//----------------------------------------
// Main
//----------------------------------------
// Few globals for help
const char FILTER_DSL[] = {
	#embed "filter-dsl-spec.txt"
	, '\0'};
const char TASK_SPEC[] = {
	#embed "task-format-spec.txt"
	, '\0'};
// Small helpers for subcommands
void args_action(void) {
	cbuild_flag_new("filter", .short_option = 'f', .num_arguments = 1,
		.argument_desc = "DSL", .group = "Subcommand flags", .desc = "Filtering DSL.");
	cbuild_flag_new("uid", .short_option = 'i', .num_arguments = 1, .argument_desc = "ID",
		.group = "Subcommand flags",
		.desc = "Task ID (datestamp+timestamp+timezone). Overrides '--filter' option.");
}
// List of subcommands
typedef enum {
	SUBCMD_ARGS,
	SUBCMD_PRE,
	SUBCMD_LOOP,
	SUBCMD_POST,
} subcmd_stage_t ;
struct subcmd_t {
	const char* name;
	const char* desc;
	bool (*fn)(subcmd_stage_t stage, const void* arg); // 'task_t* task' for LOOP, 'const char* base' for PRE/POST, 'NULL' for ARGS
};
// Subcommand implementations
@pm[subcmd](.name = "new", .desc = "Create new task. Uses '$EDITOR' to write task file.");
bool subcmd_new(subcmd_stage_t stage, const void* arg) {
	if (stage == SUBCMD_ARGS) {
		cbuild_flag_new("priority", .num_arguments = 1, .argument_desc = "number",
			.group = "Subcommand flags",
			.desc = "Priority value. Used by 'new' subcommand with default value is "__CBUILD_XSTRINGIFY(DEFAULT_PRIORITY)" to set priority of new task.");
		cbuild_flag_new("tags", .num_arguments = -1, .argument_desc = "number",
			.group = "Subcommand flags",
			.desc = "Tags for 'new' subcommand. Default value is an empty list.");
	} else if (stage == SUBCMD_PRE) {
		return create_task(arg);
	}
	return true;
}
@pm[subcmd](.name = "ls", .desc = "List all tasks. Can use filtering to list only some subset.");
bool subcmd_ls(subcmd_stage_t stage, const void* arg) {
	if (stage == SUBCMD_ARGS) {
		args_action();
	} else if (stage == SUBCMD_LOOP) {
		print_task(arg);
	}
	return true;
}
@pm[subcmd](.name = "cat", .desc = "Print task file (task.md) with highlighting.");
bool subcmd_cat(subcmd_stage_t stage, const void* arg) {
	static tshl_t tshl = {0};
	static const char* base = NULL;
	if (stage == SUBCMD_ARGS) {
		args_action();
	} else if (stage == SUBCMD_PRE) {
		tshl = tshl_init(load_parser, get_query_dir);
		base = arg;
	} else if (stage == SUBCMD_LOOP) {
		return cat_task(base, &tshl, arg);
	}
	return true;
}
@pm[subcmd](.name = "dir", .desc = "List all files in task directory recursively.");
bool subcmd_dir(subcmd_stage_t stage, const void* arg) {
	static const char* base = NULL;
	if (stage == SUBCMD_ARGS) {
		args_action();
	} else if (stage == SUBCMD_PRE) {
		base = arg;
	} else if (stage == SUBCMD_LOOP) {
		return dir_task(base, arg);
	}
	return true;
}
@pm[subcmd](.name = "edit", .desc = "Edit task file (task.md) with '$EDITOR'.");
bool subcmd_edit(subcmd_stage_t stage, const void* arg) {
	static const char* base = NULL;
	if (stage == SUBCMD_ARGS) {
		args_action();
		cbuild_flag_new("editor", .num_arguments = 1, .argument_desc = "cmd",
			.group = "Subcommand flags",
			.desc = "Set editor command. Override '$EDITOR' and use same format.");
	} else if (stage == SUBCMD_PRE) {
		base = arg;
		if (cbuild_flag_get_flag("editor") == NULL && getenv("EDITOR") == NULL) {
			cbuild_log_error("Environment variable '$EDITOR' is not available and no '--editor' flag found.");
			return false;
		}
	} else if (stage == SUBCMD_LOOP) {
		const char* editor = getenv("EDITOR");
		if (cbuild_flag_get_flag("editor")) editor = cbuild_flag_get_flag("editor")->data[0];
		cbuild_cmd_t cmd = {0};
		cbuild_da_append_many(&cmd, "sh", "-c");
		cbuild_da_append(&cmd, cbuild_temp_sprintf("%s \"%s\"", editor,
				shell_escape(cbuild_temp_sprintf("%s/%s/task.md", base, task_uid(arg)))));
		if (!cbuild_cmd_run(&cmd)) return false;
		cbuild_da_clear(&cmd);
	}
	return true;
}
@pm[subcmd](.name = "tags", .desc = "List all available tags.");
bool subcmd_tags(subcmd_stage_t stage, const void* arg) {
	static struct taglist_t tags = {0};
	if (stage == SUBCMD_ARGS) {
		args_action();
	} else if (stage == SUBCMD_LOOP) {
		cbuild_span_foreach(&((task_t*)arg)->tags, t) {
			bool found = false;
			cbuild_span_foreach(&tags, tg) {
				if (cbuild_sv_cmp(*t, *tg) == 0) {
					found = true;
					break;
				}
			}
			if (!found) cbuild_da_append(&tags, *t);
		}
	} else if (stage == SUBCMD_POST) {
		printf("Tags:\n");
		cbuild_span_foreach(&tags, t) {
			printf("- @"CBuildSVFmt"\n", CBuildSVArg(*t));
		}
		cbuild_da_clear(&tags);
	}
	return true;
}
// Subcommands table
@pm[subcmd_table]();
struct subcmd_t* subcommand(const char* cmd) {
	for (size_t i = 0; i < SUBCOMMANDS_SIZE; i++) {
		if (strcmp(SUBCOMMANDS[i].name, cmd) == 0) return &SUBCOMMANDS[i];
	}
	return NULL;
}
// Task list
tasks_t TASKS = {0};
// Help and version printrs
void tasks_help_base(const char *app_name) {
	printf("Usage: %s [OPTIONS] <subcommand> [SUBCOMMAND-OPTIONS]\n", app_name);
	cbuild_flag_print_help();
	printf("Subcommands:\n");
	int max_cmd_len = 0;
	for (size_t i = 0; i < SUBCOMMANDS_SIZE; i++) {
		max_cmd_len = CBUILD_MAX(max_cmd_len, (int)strlen(SUBCOMMANDS[i].name));
	}
	for (size_t i = 0; i < SUBCOMMANDS_SIZE; i++) {
		printf("  %-*s    %s\n", max_cmd_len, SUBCOMMANDS[i].name, SUBCOMMANDS[i].desc);
	}
	printf("%s", TASK_SPEC);
	printf("%s", FILTER_DSL);
}
const struct subcmd_t* HELP_SUBCMD = NULL;
void tasks_help_action(const char *app_name) {
	printf("Usage: %s [OPTIONS] %s [SUBCOMMAND-OPTIONS]\n", app_name, HELP_SUBCMD->name);
	printf("%s\n", HELP_SUBCMD->desc);
	cbuild_flag_print_help();
}
void tasks_version(const char *app_name) {
	CBUILD_UNUSED(app_name);
	printf("tasks.c "SRC_VERSION" by WolodiaM\n");
	printf("License: GPL-3.0-or-later\n");
}
// Main function
int main(int argc, char** argv) {
	// Setup CLI flag parser
	cbuild_flag_set_option(CBUILD_FLAG_HELP_HOOK, tasks_help_base);
	cbuild_flag_set_option(CBUILD_FLAG_VERSION_HOOK, tasks_version);
	cbuild_flag_new("base-dir", .short_option = 'B', .num_arguments = 1, .argument_desc = "path",
		.desc = "Set base directory to search for tasks. Default value is '"DEFAULT_TASK_DIR"'.");
	cbuild_flag_new("color", .desc = "Enabled colors (default). Override $NO_COLOR and tty check.");
	cbuild_flag_new("no-color", .desc = "Disable colors. Override '--color'.");
	// Parse flags
	cbuild_flag_parse(argc, argv, .subcommands = true);
	// Decode some flags
	const char* base = "tasks";
	if (cbuild_flag_get_flag("base-dir")) base = cbuild_flag_get_flag("base-dir")->data[0];
	base = cbuild_path_normalize(base);
	// Decode subcommand
	cbuild_arglist_t* pargs = cbuild_flag_get_pargs();
	if (pargs->size == 0) {
		cbuild_log_error("Subcommand is required.");
		tasks_help_base(cbuild_flag_app_name());
		return 1;
	}
	const char* cmd = *cbuild_span_first(pargs);
	cbuild_arglist_t subcmd_args = {0};
	cbuild_span_foreach(pargs, arg) cbuild_da_append(&subcmd_args, *arg);
	// Register flags based on subcommand
	struct subcmd_t* subcmd = subcommand(cmd);
	if (subcmd == NULL) {
		cbuild_log_error("Invalid subcommand '%s'.", cmd);
		tasks_help_base(cbuild_flag_app_name());
		return 1;
	}
	HELP_SUBCMD = subcmd;
	cbuild_flag_set_option(CBUILD_FLAG_HELP_HOOK, tasks_help_action);
	subcmd->fn(SUBCMD_ARGS, NULL);
	cbuild_flag_parse((int)subcmd_args.size, subcmd_args.data,
		.keep_argv0 = true, .reset_pargs = true);
	cbuild_da_clear(&subcmd_args);
	// Search, load and parse tasks
	size_t checkpoint = cbuild_temp_checkpoint();
	struct task_walker_ctx_t walker_ctx = {.base = base, .tasks = &TASKS};
	cbuild_dir_walk(base, task_walker, .context = &walker_ctx);
	cbuild_temp_reset(checkpoint);
	// Actually execute command
	cbuild_sv_t UID = {0};
	if (cbuild_flag_get_flag("uid")) {
		const char* arg = cbuild_flag_get_flag("uid")->data[0];
		UID = cbuild_sv_from_cstr(arg);
	}
	if (!subcmd->fn(SUBCMD_PRE, base)) return 1;
	cbuild_span_foreach(&TASKS, t) {
		if (UID.data) {
			const char* tuid = task_uid(t);
			if (cbuild_sv_cmp(cbuild_sv_from_cstr(tuid), UID) != 0) continue;
		} else {
			int res = eval_dsl(t);
			if (res == 1) continue;
			if (res == -1) return 1;
		}
		if (!subcmd->fn(SUBCMD_LOOP, t)) return 1;
		cbuild_temp_reset(checkpoint);
	}
	if (!subcmd->fn(SUBCMD_POST, base)) return 1;
	return 0;
}
/* vim: set foldmethod=marker foldmarker=#pragma\ region,#pragma\ endregion : */
