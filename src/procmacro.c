//! Rust-like proc-macro implementation for C.
//! License: GPL-3.0-or-later
#include "procmacro.h"
// TODO: Add to CBuild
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
bool cbuild_sv_chop_prefix(cbuild_sv_t* sv, cbuild_sv_t prefix) {
	if (cbuild_sv_prefix(*sv, prefix)) {
		cbuild_sv_chop(sv, prefix.size);
		return true;
	}
	return false;
} 
cbuild_sv_t cbuild_sv_chop_by_delim_any(cbuild_sv_t* sv, const char* chars) {
	size_t i;
	for (i = 0; i < sv->size; i++) {
		if (strchr(chars, sv->data[i]) != NULL) break;
	}
	cbuild_sv_t ret = { .data = sv->data, .size = i };
	sv->data += (i + 1);
	sv->size -= (i + 1);
	return ret;
}
// API
cbuild_sv_t pm_get_arg(pm_args_t* args, cbuild_sv_t name) {
	cbuild_span_foreach(args, a) if (cbuild_sv_cmp(a->name, name) == 0) return a->val;
	return (cbuild_sv_t){0};
}
void pm_adjust_loc(cbuild_sb_t* sb, pm_loc_t loc) {
	cbuild_sb_appendf(sb, "#line %zu \""CBuildSVFmt"\"\n", loc.line, CBuildSVArg(loc.file));
}
pm_loc_t pm_loc_next_line(pm_loc_t loc) {
	loc.line++;
	return loc;
}
pm_loc_t pm_loc_set_file(pm_loc_t loc, cbuild_sv_t filename) {
	loc.file = filename;
	return loc;
}
bool pm_load_macro_opt(pm_ctx_t* ctx, const char* file, const char* cache,
	struct pm_load_macro_opts_t opts) {
	// Check if rebuild is actually necessary
	int check = cbuild_compare_mtime(cache, file);
	if (check < 0) return false;
	if (opts.force || check > 0) {
		// Append some basic flags to command
		cbuild_cmd_t cmd = {0};
		cbuild_da_append(&cmd, CC);
		cbuild_da_append_many(&cmd, CBUILD_CARGS_WARN);
		cbuild_da_append(&cmd, "-O3");
		cbuild_da_append(&cmd, CBUILD_CARGS_STD("gnu99"));
		cbuild_da_append_many(&cmd, "-fPIC", "-shared");
		if (opts.cb) opts.cb(&cmd);
		cbuild_da_append(&cmd, file);
		cbuild_da_append_many(&cmd, "-o", cache);
		if (!cbuild_cmd_run(&cmd, .procs = opts.procs)) {
			cbuild_da_clear(&cmd);
			return false;
		}
		cbuild_da_clear(&cmd);
	}
	void* handle = dlopen(cache, RTLD_NOW);
	cbuild_assert(handle, "Could not open dlib '%s'.\ndlerror() = \"%s\".\n", cache, dlerror());
	procmacro_t* macro = dlsym(handle, "MACRO");
	cbuild_assert(macro, "Could load macro table ('MACRO') from dlib '%s'.\ndlerror() = \"%s\".\n", cache, dlerror());
	for (procmacro_t* m = macro; m->func; m++) {
		ctx->max_priority = CBUILD_MAX(ctx->max_priority, m->priority);
	}
	cbuild_da_append(&ctx->macro, macro);
	return true;
}
// NOTE: Seems to be mandated to 16 by standard
#define PM_CTOK_MAX_RAW_STRING_DELIM 16
struct pm_ctok_t {
	// NOTE: Apps should not rely on 'extra' fields, as it is just additional
	// internal state of parser.
	enum : int {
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
	} mode;
	int16_t extra; // Used as extra state. Setting it to -1 will queue reset.
	union {
		// A lot of values here are prefixed with 'no'. It means that they are
		// inverted booleans ('0'/'false' is true, '1'/'true' is false).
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
const char* pm_ctok_mode_name[] = {
	[PM_CTOK_CODE] = "CODE",
	[PM_CTOK_PREPROC] = "PREPROCESSOR",
	[PM_CTOK_STR] = "STRING",
	[PM_CTOK_CHAR] = "CHAR",
	[PM_CTOK_COMMENT] = "COMMENT",
	[PM_CTOK_LCOMMENT] = "LINE COMMENT",
	[PM_CTOK_RSTR] = "RAW STRING",
};
int pm_ctok_next(cbuild_sv_t* text, struct pm_ctok_t *ctx) {
	// We do pre-increment. This simplify lookahead and early return.
	char ch = text->data[ctx->idx++];
	if (ctx->extra == -1) {
		ctx->mode = PM_CTOK_CODE;
		ctx->extra = 0;
		ctx->prev_ident = false;
	}
	if (ctx->mode == PM_CTOK_CODE) {
		if (!ctx->no_indent) {
			if (isspace(ch)) {
				return ch;
			} else if (ch == '#') {
				ctx->mode = PM_CTOK_PREPROC;
				ctx->extra = 0;
				return ch;
			} else {
				ctx->no_indent = true;
			}
		}
		if (isalpha((unsigned char)ch) || ch == '_') ctx->prev_ident = true;
		else ctx->prev_ident = false;
		if (ch == '"') {
			ctx->mode = PM_CTOK_STR;	
		} else if (ch == '\'') {
			ctx->mode = PM_CTOK_CHAR;
		} else if (ch == '/') {
			if (ctx->idx >= text->size) {
				cbuild_log_error("CTOK: Index overflow in lookahead.");
				return -1;
			}
			if (text->data[ctx->idx] == '/') {
				ctx->mode = PM_CTOK_LCOMMENT;
				ctx->extra = 1;
			} else if (text->data[ctx->idx] == '*') {
				ctx->mode = PM_CTOK_COMMENT;
				ctx->extra = 1;
			}
		} else if (!ctx->prev_ident && ch == 'R') {
			if (ctx->idx >= text->size) {
				cbuild_log_error("CTOK: Index overflow in lookahead.");
				return -1;
			}
			if (text->data[ctx->idx] == '"') {
				ctx->mode = PM_CTOK_RSTR;
				ctx->extra = 1;
			}
		} else if (ch == '\n') {
			ctx->no_indent = false;
		}
	} else if (ctx->mode == PM_CTOK_PREPROC) {
		if (ctx->extra == 1) { // Escaped character
			ctx->extra = 0;
		} else {
			if (ch == '\n') {
				ctx->no_indent = false;
				ctx->extra = -1;
			} else if (ch == '\\') {
				ctx->extra = 1;
			}
		}
	} else if (ctx->mode == PM_CTOK_STR) {
		if (ctx->extra == 1) { // Skip escapes
			ctx->extra = 0;
		} else {
			if (ch == '\\') {
				ctx->extra = 1;
				if (ctx->idx >= text->size) {
					cbuild_log_error("CTOK: Index overflow in lookahead.");
					return -1;
				}
			} else if (ch == '"') {
				ctx->extra = -1;
			} else if (ch == '\n') {
				ctx->no_indent = false;
				ctx->extra = -1;
			}
		}
	} else if (ctx->mode == PM_CTOK_CHAR) {
		if (ctx->extra == 1) { // Skip escapes
			ctx->extra = 0;
		} else {
			if (ch == '\\') {
				ctx->extra = 1;
				if (ctx->idx >= text->size) {
					cbuild_log_error("CTOK: Index overflow in lookahead.");
					return -1;
				}
			} else if (ch == '\'') {
				ctx->extra = -1;
			} else if (ch == '\n') {
				ctx->no_indent = false;
				ctx->extra = -1;
			}
		}
	} else if (ctx->mode == PM_CTOK_LCOMMENT) {
		if (ctx->extra == 1) { // Second '/' in '//'
			ctx->extra = 0;
		} else if (ctx->extra == 2) { // Escaped character
			ctx->extra = 0;
		} else {
			if (ch == '\n') {
				ctx->no_indent = false;
				ctx->extra = -1;
			} else if (ch == '\\') {
				ctx->extra = 2;
			}
		}
	} else if (ctx->mode == PM_CTOK_COMMENT) {
		if (ctx->extra == 1) { // '*' in '/*'
			ctx->extra = 0;
		} else if (ctx->extra == 2) {
			ctx->extra = -1;
		} else {
			if (ch == '*') {
				if (ctx->idx >= text->size) {
					cbuild_log_error("CTOK: Index overflow in lookahead.");
					return -1;
				}
				if (text->data[ctx->idx] == '/') {
					ctx->extra = 2;
				}
			}
		}
	} else if (ctx->mode == PM_CTOK_RSTR) {
		if (ctx->extra == 0) { // Body
			if (ch == ')') {
				ctx->extra = 3;
			}
		} else if (ctx->extra == 1) { // Opening '"'.
			ctx->extra = 2;
		} else if (ctx->extra == 2) { // Start of raw string
			if (ch == '(') {
				ctx->extra = 0;
				ctx->raw_delim[ctx->raw_delim_idx] = '\0';
				ctx->raw_delim_idx = 0;
			} else {
				if (ctx->raw_delim_idx == PM_CTOK_MAX_RAW_STRING_DELIM) {
					cbuild_log_error("CTOK: Too long delimiter for raw string literal.");
					return -1;
				}
				ctx->raw_delim[ctx->raw_delim_idx++] = ch;
			}
		} else if (ctx->extra == 3) { // Try to parse end
			if (ch == ctx->raw_delim[ctx->raw_delim_idx++]) {
				if (ctx->raw_delim[ctx->raw_delim_idx] == '\0') {
					ctx->extra = 4;
				}
			} else {
				ctx->raw_delim_idx = 0;
				ctx->extra = (ch == ')' ? 3 : 0);
			}
		} else if (ctx->extra == 4) { // Parse closing '"')
			if (ch == '"') {
				ctx->extra = -1;
			} else {
				// This matches what treesitter does
				ctx->raw_delim_idx = 0;
				ctx->extra = (ch == ')' ? 3 : 0);
			}
		}
	}
	return ch;
}
void pm_error_loc(cbuild_sv_t text, pm_loc_t loc, const char* fmt, ...) {
	va_list args;
	va_start(args, fmt);
	const char* nfmt = NULL;
	if (has_color()) {
		nfmt = cbuild_temp_sprintf(CBuildSVFmt":%zu:%zu: "
			CBUILD_TERM_FG(CBUILD_TERM_RED)"error:"CBUILD_TERM_RESET" Proc-macro: %s\n",
			CBuildSVArg(loc.file), loc.line, loc.column, fmt);
	} else {
		nfmt = cbuild_temp_sprintf(CBuildSVFmt":%zu:%zu: error: Proc-macro: %s\n",
			CBuildSVArg(loc.file), loc.line, loc.column, fmt);
	}
	vprintf(nfmt, args);
	va_end(args);
	size_t l = 1;
	while (text.size > 0) {
		cbuild_sv_t line = cbuild_sv_chop_by_delim(&text, '\n');
		if (l == loc.line) {
			printf(" %4zu | ", loc.column);
			cbuild_span_foreach(&line, c) {
				if (*c == '\t') printf(" ");
				else printf("%c", *c);
			}
			printf("\n");
			printf(" %4zu | %*s^\n", loc.column, (int)(loc.column - 1), "");
			break;
		}
		l++;
	}
}
// Macro use this syntax: '@pm[name_of_macro](args_of_macro)'.
struct parser_ctx_t {
	struct pm_ctok_t ctok;
	cbuild_sv_t acc;
	pm_loc_t loc;
	// This is some sort of enum, actually, I just does not want to think about names.
	// 0  - normal code.
	// 1  - Push text chunk and try opening '[' or spaces.
	// 2  - Opening '[' (or spaces.
	// 3  - Macro name.
	// 4  - Generic escape handling state for argument parser.
	// 5  - Opening '(' or spaces.
	// 6  - Closing ')' or spaces.
	// 7  - Parse ';' or spaces. Check for decorator. May push macro if no
	//      decorator is requested.
	// 8  - Parse raw arg.
	// 9  - Parse start of positional args.
	// 10 - Parse actual positional argument, optional or not. For 'TOKEN' first
	//      character would be pre-parsed in acc.
	// 11 - Parse end of positional arguments (spaces after it and ',').
	// 12 - Parse start optional positional argument. For 'TOKEN' first
	//      character would be pre-parsed in acc. For named arguments
	//      proper dispatch would be done.
	// 13 - Parse '.' in name of named argument and spaces.
	// 14 - Parse name of named argument.
	// 15 - Parse spaces before '=' and '=' in named argument.
	// 16 - Parse start of value of a named argument.
	// 17 - Parse value of named a argument. For 'TOKEN' first character would be
	//      pre-parsed in acc.
	// 18 - Parse end of value of a named argument.
	// 19 - Parse start decorator by balancing parenthesis.
	int macro;
	int args_parser;
	struct pm_chunk_t* chunk;
	struct pm_arg_t arg;
};
void pm_parser_rollback_nonl(struct parser_ctx_t* parser) {
	parser->ctok.idx--;
	parser->loc.column--;
}
bool pm_parse_arg_start(char ch, cbuild_sv_t text, struct parser_ctx_t* parser, int next) {
	if (parser->chunk->macro->args.data[parser->args_parser].type == PM_ARG_DQUOTE) {
		if (ch != '"') {
			pm_error_loc(text, parser->loc, "'\\\"' expected at the start of argument.");
			return false;
		}
		parser->acc.data = &text.data[parser->ctok.idx];
		// It will be increment on next iteration when character will be processed.
		parser->acc.size = 0;
		parser->macro = next;
	} else if (parser->chunk->macro->args.data[parser->args_parser].type == PM_ARG_QUOTE) {
		if (ch != '\'') {
			pm_error_loc(text, parser->loc, "'\\'' expected at the start of argument.");
			return false;
		}
		parser->acc.data = &text.data[parser->ctok.idx];
		// It will be increment on next iteration when character will be processed.
		parser->acc.size = 0;
		parser->macro = next;
	} else if (parser->chunk->macro->args.data[parser->args_parser].type == PM_ARG_TOKEN) {
		parser->acc.data = &text.data[parser->ctok.idx - 1]; // Include this character too
		parser->acc.size = 1;
		parser->macro = next;
	} else if (parser->chunk->macro->args.data[parser->args_parser].type == PM_ARGS_RAW) {
		pm_error_loc(text, parser->loc, "'RAW' argument type is invalid in this context.");
		return false;
	}
	return true;
}
bool pm_parse_arg_body(char ch, cbuild_sv_t text, struct parser_ctx_t* parser, int next) {
	bool positional = parser->chunk->macro->args.data[parser->args_parser].positional;
	const char* what = positional ? "a positional argument" : "a name of a named argument";
	if (parser->chunk->macro->args.data[parser->args_parser].type == PM_ARG_DQUOTE) {
		if (ch == '\n') {
			pm_error_loc(text, parser->loc, "'\\n' is not allowed inside of %s.", what);
			return false;
		} else if (ch == '\\') {
			parser->macro = 4;
		} else if (ch == '"') {
			parser->macro = next;
			return true;
		}
	} else if (parser->chunk->macro->args.data[parser->args_parser].type == PM_ARG_QUOTE) {
		if (ch == '\n') {
			pm_error_loc(text, parser->loc, "'\\n' is not allowed inside of %s.", what);
			return false;
		} else if (ch == '\\') {
			parser->macro  = 4;
		} else if (ch == '\'') {
			parser->macro = next;
			return true;
		}
	} else if (parser->chunk->macro->args.data[parser->args_parser].type == PM_ARG_TOKEN) {
		if (ch == '\n') {
			parser->loc.line++;
			parser->loc.column = 0;
			parser->macro = next;
			return true;
		} else if (isspace(ch)) {
			parser->macro = next;
			return true;
		} else if (ch == ',' || ch == ')') {
			// We need to "rollback" parser here. Only thing we can assume is that
			// previous character is not a newline so we can just rollback 'column'
			// in 'parser->loc' without touch 'line'.
			pm_parser_rollback_nonl(parser);
			parser->macro = next;
			return true;
		}
	}
	parser->acc.size++;
	return true;
}
bool pm_parse_push_macro(pm_ctx_t* ctx, cbuild_sv_t text, struct parser_ctx_t* parser) {
	cbuild_span_foreach(&parser->chunk->macro->args, arg) {
		if (!arg->optional) {
			bool found = false;
			cbuild_span_foreach(&parser->chunk->args, farg) {
				if (cbuild_sv_cmp(arg->name, farg->name) == 0) {
					found = true;
					break;
				}
			}
			if (!found) {
				pm_error_loc(text, parser->chunk->args.loc,
					"Required argument '"CBuildSVFmt"' not found.", CBuildSVArg(arg->name));
				return false;
			}
		}
	}
	cbuild_da_append(&ctx->chunks, *parser->chunk);
	memset(parser->chunk, 0, sizeof(struct pm_chunk_t));
	parser->macro = 0;
	parser->args_parser = 0;
	parser->arg.val = cbuild_sv_from_parts(NULL, 0);
	parser->arg.name = cbuild_sv_from_parts(NULL, 0);
	return true;
}
bool pm_queue_file(pm_ctx_t* ctx, const char* in, const char* out, bool force) {
	// Push first chunk - file
	struct pm_chunk_t chunk = {0};
	chunk.type = PM_CHUNK_FILE;
	const char* inc = cbuild_arena_memdup(&ctx->buffer, in, strlen(in));
	chunk.in = cbuild_sv_from_parts(inc, strlen(in));
	const char* outc = cbuild_arena_memdup(&ctx->buffer, out, strlen(out));
	chunk.out = cbuild_sv_from_parts(outc, strlen(out));
	cbuild_sb_t data = {0};
	if (!cbuild_file_read(in, &data)) return false;
	chunk.data = data;
	chunk.force = force;
	cbuild_da_append(&ctx->chunks, chunk);
	// Prepare parser
	cbuild_sv_t text = cbuild_sb_to_sv(data); // File content
	struct parser_ctx_t parser = {0};
	parser.acc.data = text.data;
	parser.loc.file = cbuild_sv_from_parts(inc, strlen(in));
	parser.loc.line = 1;
	parser.loc.column = 0;
	parser.chunk = &chunk;
	// Run parser character by character
	while (parser.ctok.idx < text.size) {
		if (parser.macro == 0 || parser.macro == 8 || parser.macro == 19) {
			// Use ctok to detect parts that are code
			int next = pm_ctok_next(&text, &parser.ctok);
			if (next == -1) return false;
			parser.loc.column++;
			char ch = (char)next;
			if (ch == '\n') {
				parser.loc.line++;
				parser.loc.column = 0;
			}
			if (parser.macro == 0) {
				// If inside of code, check if we call a proc-macro
				if (parser.ctok.mode == PM_CTOK_CODE) {
					// ctok.idx points to next char here
					if (ch == '@' && (parser.ctok.idx + 1) < text.size &&
						text.data[parser.ctok.idx] == 'p' && text.data[parser.ctok.idx + 1] == 'm') {
						// +1 points to 'm' and +2 points to first character of macro call
						parser.ctok.idx += 2;
						parser.macro = 1;
						parser.loc.column += 2;
						continue;
					}
				}
				// Increment accumulator
				parser.acc.size++;
			} else if (parser.macro == 8) {
				if (parser.ctok.mode == PM_CTOK_CODE) {
					if (ch == '(') parser.args_parser++;
					else if (ch == ')') parser.args_parser--;
				}
				if (parser.args_parser == 0) {
					parser.macro = 7;
					parser.arg.val = parser.acc;
					parser.acc.size = 0;
					cbuild_da_append(&parser.chunk->args, parser.arg);
					continue;
				}
				parser.acc.size++;
			} else if (parser.macro == 19) {
				if (parser.ctok.mode == PM_CTOK_CODE) {
					if (!isspace(ch)) {
						if (parser.chunk->body.loc.line == 0) {
							parser.chunk->body.loc = parser.loc;
							parser.acc.data = &text.data[parser.ctok.idx - 1];
						}
						if (ch == '{') parser.args_parser++;
						else if (ch == '}') parser.args_parser--;
					}
				}
				parser.acc.size++;
				if (parser.args_parser == 0 && ch == '}') {
					parser.chunk->body.text = parser.acc;
					if (!pm_parse_push_macro(ctx, text, &parser)) return false;
					parser.acc.size = 0;
					parser.acc.data = &text.data[parser.ctok.idx];
					continue;
				}
			}
		} else {
			char ch = text.data[parser.ctok.idx++];
			parser.loc.column++;
			if (parser.macro == 1) { // Push text chunk and try opening '[' or spaces.
				// Push text chunk
				memset(parser.chunk, 0, sizeof(struct pm_chunk_t));
				parser.chunk->type = PM_CHUNK_TEXT;
				parser.chunk->text = parser.acc;
				cbuild_da_append(&ctx->chunks, *parser.chunk);
				memset(parser.chunk, 0, sizeof(struct pm_chunk_t));
				parser.chunk->type = PM_CHUNK_MACRO;
				parser.chunk->args.loc = parser.loc;
				parser.chunk->args.loc.column -= 3;
				parser.acc.size = 0;
				parser.acc.data = &text.data[parser.ctok.idx];
				// Actually do parsing for this step
				if (ch == '\n') {
					pm_error_loc(text, parser.loc, "'\\n' is not allowed between '@pm' and '['.");
					return false;
				} else if (isspace(ch)) {
					parser.macro = 2;
					continue;
				} else if (ch != '[') {
					pm_error_loc(text, parser.loc, "'[' expected after '@pm'.");
					return false;
				}
				parser.macro = 3;
			} else if (parser.macro == 2 ) {
				if (ch == '\n') { // Opening '[' or spaces.
					pm_error_loc(text, parser.loc, "'\\n' is not allowed between '@pm' and '['.");
					return false;
				} else if (isspace(ch)) {
					continue;
				} else if (ch != '[') {
					pm_error_loc(text, parser.loc, "'[' expected after '@pm'.");
					return false;
				}
				parser.macro = 3;
			} else if (parser.macro == 3) { // Macro name.
				if (ch == ']') {
					cbuild_span_foreach(&ctx->macro, mlib) {
						for (procmacro_t* m = *mlib; m->func; m++) {
							if (cbuild_sv_cmp(parser.acc, m->name) == 0) {
								parser.chunk->macro = m;
							}
						}
					}
					if (parser.chunk->macro == NULL) {
						parser.loc.column -= (parser.acc.size + 1);
						pm_error_loc(text, parser.loc, "Macro '"CBuildSVFmt"' not found.",
							CBuildSVArg(parser.acc));
						parser.loc.column += (parser.acc.size + 1);
						return false;
					}
					parser.acc.size = 0;
					parser.macro = 5;
					continue;
				} else if (ch == '\n') {
					pm_error_loc(text, parser.loc, "'\\n' is not allowed in macro name.");
					return false;
				}
				parser.acc.size++;
			} else if (parser.macro == 4) { // Generic escape handling for argument parser.
				bool positional = parser.chunk->macro->args.data[parser.args_parser].positional;
				if (ch == '\n') {
					if (positional) {
						pm_error_loc(text, parser.loc,
							"'\\n' is not allowed inside of a positional argument.");
					} else {
						pm_error_loc(text, parser.loc,
							"'\\n' is not allowed inside of a value of a named argument.");
					}
					return false;
				}
				if (positional) parser.macro = 10;
				else parser.macro = 17;
				parser.acc.size++;
			} else if (parser.macro == 5) { // Opening '(' or spaces.
				if (ch == '\n') {
					pm_error_loc(text, parser.loc, "'\\n' is not allowed between '@pm[...]' and '('.");
					return false;
				} else if (isspace(ch)) {
					continue;
				} else if (ch != '(') {
					pm_error_loc(text, parser.loc, "'(' expected after '@pm[...]'.");
					return false;
				}
				if (parser.chunk->macro->args.size == 0) { // No arguments.
					parser.macro = 6;
				} else if (parser.chunk->macro->args.size == 1 &&
					parser.chunk->macro->args.data[0].type == PM_ARGS_RAW &&
					parser.chunk->macro->args.data[0].positional &&
					!parser.chunk->macro->args.data[0].optional) { // 'RAW' arguments.
					parser.args_parser = 1; // Open '(' is already found.
					parser.arg.name = parser.chunk->macro->args.data[0].name;
					parser.acc.data = &text.data[parser.ctok.idx];
					parser.macro = 8;
				} else if (parser.chunk->macro->args.data[0].positional &&
					!parser.chunk->macro->args.data[0].optional) { // Required positional argument.
					parser.macro = 9;
				} else if (parser.chunk->macro->args.data[0].positional &&
					parser.chunk->macro->args.data[0].optional) { // Optional positional argument.
					parser.macro = 12;
				} else if (!parser.chunk->macro->args.data[0].positional) { // Named argument
					parser.macro = 13;
				}
				parser.acc.size = 0; // We reuse it in any case
			} else if (parser.macro == 6) { // Closing ')' or spaces.
				if (ch == '\n') {
					parser.loc.line++;
					parser.loc.column = 0;
				} else if (isspace(ch)) {
				} else if (ch == ')') {
					parser.macro = 7;
				} else {
					pm_error_loc(text, parser.loc, "')' expected after '@pm[...]('.");
					return false;
				}
			} else if (parser.macro == 7) { // Decorator parser
				if (ch == '\n') {
					parser.loc.line++;
					parser.loc.column = 0;
					if (parser.chunk->macro->decorator == PM_DEC_NONE) {
						if (!pm_parse_push_macro(ctx, text, &parser)) return false;
						parser.acc.size = 0;
						parser.acc.data = &text.data[parser.ctok.idx];
					} else {
						parser.args_parser = 0;
						parser.macro = 19;
					}
					continue;
				} else if (isspace(ch) || ch == ';') {
					// Either spaces or ';' is allowed after a decorator macro
					continue;
				}
				pm_error_loc(text, parser.loc, "Unexpected character found: %c.", ch);
				return false;
			} else if (parser.macro == 9) { // Parse start of positional args.
				if (ch == '.') {
					pm_error_loc(text, parser.loc, "Positional argument starts from '.'.");
					return false;
				} else if (ch == '\n') {
					parser.loc.line++;
					parser.loc.column = 0;
					continue;
				} else if (isspace(ch)) {
					continue;
				}
				if (!pm_parse_arg_start(ch, text, &parser, 10)) return false;
			} else if (parser.macro == 10) { // Parse actual positional argument.
				if (!pm_parse_arg_body(ch, text, &parser, 11)) return false;
			} else if (parser.macro == 11) { // Parse end of positional argument
				if (ch == '\n') {
					parser.loc.line++;
					parser.loc.column = 0;
					continue;
				} else if (isspace(ch)) {
					continue;
				} else if (ch == ',' || ch == ')') {
					parser.arg.name = parser.chunk->macro->args.data[parser.args_parser++].name;
					parser.arg.val = parser.acc;
					cbuild_da_append(&parser.chunk->args, parser.arg);
					parser.acc.size = 0;
					if (ch == ')' || parser.chunk->macro->args.size == (size_t)parser.args_parser) { 
						parser.macro = 7;
					} else if (parser.chunk->macro->args.data[parser.args_parser].positional &&
						!parser.chunk->macro->args.data[parser.args_parser].optional) {
						parser.macro = 9;
					} else if (parser.chunk->macro->args.data[parser.args_parser].positional &&
						parser.chunk->macro->args.data[parser.args_parser].optional) {
						parser.macro = 12;
					} else if (!parser.chunk->macro->args.data[parser.args_parser].positional) {
						parser.macro = 13;
					} else if (parser.chunk->macro->args.data[parser.args_parser].type == PM_ARGS_RAW) {
						pm_error_loc(text, parser.loc, "'RAW' argument type is invalid in this context.");
						return false;
					}
					continue;
				}
				pm_error_loc(text, parser.loc, "Unexpected character found: %c.", ch);
				return false;
			} else if (parser.macro == 12) { // Parse start of optional positional argument.
				if (ch == '.') {
					pm_parser_rollback_nonl(&parser);
					parser.macro = 13;
					continue;
				} else if (ch == '\n') {
					parser.loc.line++;
					parser.loc.column = 0;
					continue;
				} else if (isspace(ch)) {
					continue;
				}
				if (!pm_parse_arg_start(ch, text, &parser, 10)) return false;
			} else if (parser.macro == 13) { // Parse '.' in name of named argument and spaces.
				if (ch == '\n') {
					parser.loc.line++;
					parser.loc.column = 0;
					continue;
				} else if (isspace(ch)) {
					continue;
				} else if (ch == '.') {
					parser.macro = 14;
					parser.acc.data = &text.data[parser.ctok.idx];
					continue;
				}
				pm_error_loc(text, parser.loc, "Named argument does not start from '.'.");
				return false;
			} else if (parser.macro == 14) { // Parse name of named argument.
				if (ch == '\n') {
					pm_error_loc(text, parser.loc, 
						"'\\n' is not allowed inside of a name of named argument.");
					continue;
				} else if (isspace(ch)) {
					parser.arg.name = parser.acc;
					parser.args_parser = -1;
					for (size_t i = 0; i < parser.chunk->macro->args.size; i++) {
						if (cbuild_sv_cmp(parser.chunk->macro->args.data[i].name, parser.acc) == 0) {
							parser.args_parser = (int)i;
							break;
						}
					}
					if (parser.args_parser == -1) {
						pm_error_loc(text, parser.loc, 
							"Unknown named argumennt '"CBuildSVFmt"'", CBuildSVArg(parser.acc));
						return false;
					} else if (parser.chunk->macro->args.data[parser.args_parser].positional) {
						parser.loc.column -= parser.acc.size;
						pm_error_loc(text, parser.loc, 
							"Argument '"CBuildSVFmt"' is a positional argument.", CBuildSVArg(parser.acc));
						parser.loc.column += parser.acc.size;
						return false;
					}
					parser.macro = 15;
					continue;
				}
				parser.acc.size++;
			} else if (parser.macro == 15) { // Parse spaces before '=' and '=' in named argument.
				if (ch == '\n') {
					parser.loc.line++;
					parser.loc.column = 0;
					continue;
				} else if (isspace(ch)) {
					continue;
				} else if (ch == '=') {
					parser.macro = 16;
					continue;
				}
				pm_error_loc(text, parser.loc, "Named argumen's name is not followed by '='.");
				return false;
			} else if (parser.macro == 16) { // Parse start of value of a named argument
				if (ch == '\n') {
					parser.loc.line++;
					parser.loc.column = 0;
					continue;
				} else if (isspace(ch)) {
					continue;
				}
				if (!pm_parse_arg_start(ch, text, &parser, 17)) return false;
			} else if (parser.macro == 17) { // Parse value of a named argument.
				if (!pm_parse_arg_body(ch, text, &parser, 18)) return false;
			} else if (parser.macro == 18) { // Parse end of value of a named argument.
				if (ch == '\n') {
					parser.loc.line++;
					parser.loc.column = 0;
					continue;
				} else if (isspace(ch)) {
					continue;
				} else if (ch == ',' || ch == ')') {
					parser.arg.val = parser.acc;
					cbuild_da_append(&parser.chunk->args, parser.arg);
					parser.acc.size = 0;
					if (ch == ')') { 
						parser.macro = 7;
					} else {
						parser.macro = 13;
					}
					continue;
				}
				pm_error_loc(text, parser.loc, "Unexpected character found: %c.", ch);
				return false;
			}
		}
	}
	if (parser.macro != 0) {
		pm_error_loc(text, parser.loc, "Unterminated proc-macro call.");
	}
	if (parser.acc.size > 0) {
		memset(parser.chunk, 0, sizeof(struct pm_chunk_t));
		parser.chunk->type = PM_CHUNK_TEXT;
		parser.chunk->text = parser.acc;
		cbuild_da_append(&ctx->chunks, *parser.chunk);
	}
	return true;
}
bool pm_write_file(struct pm_chunk_t* file, cbuild_sb_t* tmp) {
	if (file->force) {
		if (!cbuild_file_write(cbuild_sv_to_cstr_temp(file->out), tmp)) return false;
	} else {
		const char* out = cbuild_sv_to_cstr_temp(file->out);
		bool changed = false;
		cbuild_sb_t old_sb = {0};
		if (!cbuild_file_check(out)) {
			changed = true;
		} else {
			if (!cbuild_file_read(out, &old_sb)) {
				// Some error happened, so we just overwrite file and pray it works ;)
				changed = true;
			} else {
				// We know that first 3 lines are just our header and they do nothing.
				// But it has datestamp and timestamp which breaks comparison.
				// Line 4 is a '#line' directive and it is important as it store input
				// file path, so we want to compare it.
				cbuild_sv_t old = cbuild_sb_to_sv(old_sb);
				cbuild_sv_chop_by_delim(&old, '\n');
				cbuild_sv_chop_by_delim(&old, '\n');
				cbuild_sv_chop_by_delim(&old, '\n');
				// If file is malformed - hash will tell ;)
				cbuild_sv_t new = cbuild_sb_to_sv(*tmp);
				cbuild_sv_chop_by_delim(&new, '\n');
				cbuild_sv_chop_by_delim(&new, '\n');
				cbuild_sv_chop_by_delim(&new, '\n');
				changed = (cbuild_sv_cmp(old, new) != 0);
				cbuild_da_clear(&old_sb);
			}
		}
		if (changed) {
			if (!cbuild_file_write(cbuild_sv_to_cstr_temp(file->out), tmp)) return false;
		}
	}
	return true;
}
bool pm_run(pm_ctx_t* ctx) {
	// Loop over all priorities
	cbuild_sb_t tmp = {0};
	for (size_t priority = 0; priority <= ctx->max_priority; priority++) {
		// Loop over all macro chunk and evaluate macro for a given priority
		cbuild_span_foreach(&ctx->chunks, c) {
			if (c->type == PM_CHUNK_MACRO) {
				if (c->macro->priority == priority) {
					if (c->macro->decorator == PM_DEC_NONE) {
						((pm_dn_func)(c->macro->func))(c->args, &tmp);
						pm_loc_t next = c->args.loc;
						next.line++;
						next.column = 1;
						pm_adjust_loc(&tmp, next);
					} else if (c->macro->decorator == PM_DEC_STRUCT) {
						((pm_ds_func)(c->macro->func))(c->args, c->body, &tmp);
					} else if (c->macro->decorator == PM_DEC_FUNC) {
						((pm_df_func)(c->macro->func))(c->args, c->body, &tmp);
					} else {
						CBUILD_UNREACHABLE("Proc-macro: Invalid decorator type.");
					}
					cbuild_da_clear(&c->args);
					const char* data = cbuild_arena_memdup(&ctx->buffer, tmp.data, tmp.size);
					c->text = cbuild_sv_from_parts(data, tmp.size);
					c->type = PM_CHUNK_MACRO_RES;
					tmp.size = 0;
				}
			}
		}
	}
	// Reconstruct files
	tmp.size = 0;
	struct pm_chunk_t* file = NULL;
	cbuild_span_foreach(&ctx->chunks, c) {
		if (c->type == PM_CHUNK_TEXT) {
			cbuild_sb_append_sv(&tmp, c->text);
		} else if (c->type == PM_CHUNK_MACRO_RES) {
			cbuild_sb_append_sv(&tmp, c->text);
		} else if (c->type == PM_CHUNK_FILE) {
			if (file) {
				// Try to write file
				bool res = pm_write_file(file, &tmp);
				// Reset state
				cbuild_da_clear(&tmp);
				if (!res) return false;
			}
			// Prepare for the next file 
			tmp.size = 0;
			file = c;
			cbuild_sb_append_cstr(&tmp, "// Generated file. DO NOT EDIT DIRECTLY!\n");
			cbuild_sb_appendf(&tmp, "// Generated from "CBuildSVFmt".\n", CBuildSVArg(c->in));
			char datestamp[16] = {0};
			char timestamp[16] = {0};
			time_t t = time(NULL);
			struct tm* tm = localtime(&t);
			strftime(datestamp, 15, "%F", tm);
			strftime(timestamp, 15, "%T", tm);
			cbuild_sb_appendf(&tmp, "// Generated on %s at %s.\n", datestamp, timestamp);
			cbuild_sb_appendf(&tmp, "#line 1 \""CBuildSVFmt"\"\n", CBuildSVArg(c->in));
		} else if (c->type == PM_CHUNK_MACRO) {
			CBUILD_UNREACHABLE("No PM_CHUNK_MACRO chunks should be present after evaluation.");
		}
	}
	bool res = pm_write_file(file, &tmp);
	cbuild_da_clear(&tmp);
	return res;
}
void pm_clear(pm_ctx_t* ctx) {
	cbuild_arena_reset(&ctx->buffer, 0);
	cbuild_span_foreach(&ctx->chunks, chunk) {
		if (chunk->type == PM_CHUNK_FILE) cbuild_da_clear(&chunk->data);
		else if (chunk->type == PM_CHUNK_MACRO) cbuild_da_clear(&chunk->args);
	}
	cbuild_da_clear(&ctx->chunks);
}
