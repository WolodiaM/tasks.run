//! Header for rust-like proc-macro.
//! License: GPL-3.0-or-later
#ifndef __PROCMACRO_H__
#define __PROCMACRO_H__
#include "../include/cbuild.h"
// Proc-macro API
typedef struct {
	size_t line;
	size_t column;
	cbuild_sv_t file;
} pm_loc_t;
typedef struct {
	struct pm_arg_t {
		cbuild_sv_t name;
		cbuild_sv_t val;
	}* data;
	size_t size;
	size_t capacity;
	cbuild_sv_t text;
	pm_loc_t loc;
	size_t num_lines;
} pm_args_t;
typedef struct {
	cbuild_sv_t text;
	pm_loc_t loc;
} pm_body_t;
typedef bool (*pm_dn_func)(pm_args_t args, cbuild_sb_t* out);
typedef bool (*pm_df_func)(pm_args_t args, pm_body_t body, cbuild_sb_t* out);
typedef bool (*pm_ds_func)(pm_args_t args, pm_body_t body, cbuild_sb_t* out);
enum pm_argdef_type_t : uint8_t {
	PM_ARG_DQUOTE = 0, // Argument wrapped in double quotes.
	PM_ARG_QUOTE,      // Argument wrapped in single quotes.
	PM_ARG_TOKEN,      // Unquoted argument, but it can not use ','.
	PM_ARGS_RAW,       // Treat everything until closing ')' as argument, balancing parenthesis.
};
enum pm_decorator_t {
	PM_DEC_NONE,
	PM_DEC_STRUCT,
	PM_DEC_FUNC,
};
struct pm_argdef_t {
	cbuild_sv_t name;
	union {
		struct {
			uint8_t optional : 1;
			uint8_t positional : 1; // Must be before all non-positional. If marked as optional too must not be followed by non-optional positional.
			uint8_t : 6;
		};
		uint8_t flags;
	};
	// Just for validation and maybe some cleanup of runner side. Macro would receive all arguments as strings.
	enum pm_argdef_type_t type;
};
typedef struct {
	enum pm_decorator_t decorator;
	void* func; // NULL here marks last entry
	size_t priority;
	cbuild_sv_t name;
	struct {
		struct pm_argdef_t* data;
		size_t size;
	} args;
} procmacro_t;
#define PROCMACRO(name_, func_, priority_, dec_, ...)                \
	(procmacro_t){                                                     \
		.name = cbuild_sv_from_lit(name_),                               \
		.func = (func_),                                                 \
		.priority = priority_,                                           \
		.decorator = dec_,                                               \
		.args = {                                                        \
			.data = (void*)(struct pm_argdef_t[]){__VA_ARGS__},            \
			.size = cbuild_arr_len(((struct pm_argdef_t[]){__VA_ARGS__})), \
		}                                                                \
	}
#define PM_ARG(name_, ...)             \
	(struct pm_argdef_t){                \
		.name = cbuild_sv_from_lit(name_), \
		__VA_ARGS__                        \
	}
#define PM_END() (procmacro_t){.func = NULL}
cbuild_sv_t pm_get_arg(pm_args_t* args, cbuild_sv_t name);
void pm_adjust_loc(cbuild_sb_t* sb, pm_loc_t loc);
pm_loc_t pm_loc_next_line(pm_loc_t loc);
pm_loc_t pm_loc_set_file(pm_loc_t loc, cbuild_sv_t filename);
void pm_error_loc(cbuild_sv_t text, pm_loc_t loc, const char* fmt, ...);
void pm_gen(cbuild_sb_t* out, size_t indent, const char* str);
CBUILD_ATTR_PRINTF(3,
	void pm_genf(cbuild_sb_t* out, size_t indent, const char* fmt, ...));
void pm_genl(cbuild_sb_t* out, size_t indent, const char* str);
CBUILD_ATTR_PRINTF(3,
	void pm_genlf(cbuild_sb_t* out, size_t indent, const char* fmt, ...));
// CTOK
// NOTE: Seems to be mandated to 16 by the standard
#define PM_CTOK_MAX_RAW_STRING_DELIM 16
struct pm_ctok_t {
	// NOTE: Apps should not rely on 'extra' fields, as it is just additional
	// internal state of parser.
	enum pm_ctok_mode_t : int16_t {
		// Default state - Code.
		PM_CTOK_CODE = 0,
		// Preprocessor directive.
		PM_CTOK_PREPROC,
		// String literal.
		PM_CTOK_STR,
		// Character literal.
		PM_CTOK_CHAR,
		// C++-style comment.
		PM_CTOK_COMMENT,
		// C-style comment.
		PM_CTOK_LCOMMENT,
		// GNU raw string.
		PM_CTOK_RSTR,
		// Number of modes
		PM_CTOK_MODES_COUNT,
	} mode;
	int16_t extra; // Used as extra state. Setting it to -1 will queue reset.
	union {
		// A lot of values here are prefixed with 'no'. It means that they are
		// inverted booleans ('0'/'false' is true, '1'/'true' is false). Description
		// is given as for normal booleans (e.g., is it says "value means foo is
		// active", then 'foo' is active when value is '0').
		struct {
			uint16_t no_indent  : 1; // Spacing before first character on line.
			uint16_t prev_ident : 1; // Previous character was a space. Used only in 'CODE'.
			uint16_t : 14;
		};
		uint16_t flags;
	};
	size_t idx;
	size_t raw_delim_idx;
	char raw_delim[PM_CTOK_MAX_RAW_STRING_DELIM + 1];
};
extern const char* pm_ctok_mode_name[PM_CTOK_MODES_COUNT];
int pm_ctok_next(cbuild_sv_t* text, struct pm_ctok_t *ctx);
// Build system API
struct pm_chunk_t {
	enum {
		PM_CHUNK_TEXT,      // Raw text. Use first union element.
		PM_CHUNK_MACRO,     // Macro call. Use second union element.
		PM_CHUNK_MACRO_RES, // Result of a macro call. Use first union element.
		PM_CHUNK_FILE,      // Store file name. Use third union element.
	} type;
	union {
		cbuild_sv_t text;
		struct {
			procmacro_t* macro;
			pm_args_t args;
			pm_body_t body;
		};
		struct {
			bool force; // Always overwrite this file
			cbuild_sv_t in;
			cbuild_sv_t out;
			cbuild_sb_t data;
		};
	};
};
typedef struct {
	// List of loaded macro
	struct {
		procmacro_t** data;
		size_t size;
		size_t capacity;
	} macro;
	// Maximum priority for all loaded macro
	size_t max_priority;
	// Must be allocated by caller. Buffer used for output and for filenames. Asserts on overflow.
	cbuild_arena_t buffer;
	// List of queued file chunks
	struct {
		struct pm_chunk_t* data;
		size_t size;
		size_t capacity;
	} chunks;
} pm_ctx_t;
// All macro must be loaded before starting to queue files.
// 'force' disables mtime check.
// 'cb' allows to change command (called after base args are added but before
// file is added) but can be NULL.
#define pm_load_macro(ctx, file, cache, ...) \
	pm_load_macro_opt(ctx, file, cache, (struct pm_load_macro_opts_t){__VA_ARGS__})
struct pm_load_macro_opts_t {
	bool force; // Force rebuild
	void (*cb)(cbuild_cmd_t* cmd); // Change command if non-NULL
	cbuild_proclist_t* procs; // Make compilation async if non-NULL
};
bool pm_load_macro_opt(pm_ctx_t* ctx, const char* file, const char* cache,
	struct pm_load_macro_opts_t opts);
// Load macro from raw metadata
void pm_load_macro_raw(pm_ctx_t* ctx, procmacro_t* macro);
// Parse and queue file. Does not run macro in it.
// 'force' disables mtime check. If such checks marks file as not changed
// it will not be processed.
bool pm_queue_file(pm_ctx_t* ctx, const char* in, const char* out, bool force);
// Run all macro and write output files.
bool pm_run(pm_ctx_t* ctx);
// Clear parsed files cache and 'ctx->buffer' arena.
void pm_clear(pm_ctx_t* ctx);
#endif // __PROCMACRO_H__
