//! Rust-like proc-macro implementation for C.
//! License: GPL-3.0-or-later
#include "procmacro.h"
// TODO: Add to CBuild
bool cbuild_sv_chop_prefix(cbuild_sv_t* sv, cbuild_sv_t prefix) {
	if (cbuild_sv_prefix(*sv, prefix)) {
		cbuild_sv_chop(sv, prefix.size);
		return true;
	}
	return false;
} 
cbuild_sv_t cbuild_sv_chop_by_delim_any(cbuild_sv_t* sv, const char* chars) {
	// TODO: This may greatly benefit from SIMD if I ever got around to learn it ;)
	// And I would need 6 implementations then - for SSE4 (or maybe older?), for
	// AVX2, for ARM NEON, for something Apple uses on its M series (it has its
	// own vector extension if I am not mistaken), for RISC-V vector extension (it
	// has some) and using normal loop, selected at compile time based on CPU (to
	// add only supported by current arch) and then at runtime to select what is
	// supported. GCC technically has something to help with such code selection
	// at runtime.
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
cbuild_sv_t pm_get_arg(procmacro_args_t* args, cbuild_sv_t key) {
	cbuild_span_foreach(args, a) if (cbuild_sv_cmp(a->key, key) == 0) return a->val;
	return (cbuild_sv_t){0};
}
void pm_adjust_loc(cbuild_sb_t* sb, size_t loc) {
	cbuild_sb_appendf(sb, "#line %zu\n", loc);
}
// Loader
// TODO: Allow paralel compilation for this. Maybe separate compile and load?
bool pm_load_macro(pm_ctx_t* ctx, const char* file, const char* cache, bool force) {
	int mtime = cbuild_compare_mtime(cache, file);
	if (mtime < 0) return false;
	if (force || mtime > 0) {
		// TODO: Way to override this
		cbuild_cmd_t cmd = {0};
		cbuild_da_append(&cmd, CC);
		cbuild_da_append(&cmd, CBUILD_CARGS_WARN);
		cbuild_da_append(&cmd, CBUILD_CARGS_DEBUG_GDB);
		cbuild_da_append(&cmd, "-O3");
		cbuild_da_append(&cmd, CBUILD_CARGS_STD("gnu23"));
		cbuild_da_append_many(&cmd, "-fPIC", "-shared");
		cbuild_da_append(&cmd, file);
		cbuild_da_append_many(&cmd, "-o", cache);
		if (!cbuild_cmd_run(&cmd)) return false;
		cbuild_da_clear(&cmd);
	}
	void* handle = dlopen(cache, RTLD_NOW);
	cbuild_assert(handle, "Could not open dlib '%s'.\ndlerror() = \"%s\".\n", cache, dlerror());
	procmacro_t* macro_table = dlsym(handle, "MACRO");
	cbuild_assert(macro_table, "Could load macro table ('MACRO') from dlib '%s'.\ndlerror() = \"%s\".\n", cache, dlerror());
	struct pm_macro_t macro = {
		.file = file,
		.cache = cache,
		.handle = handle,
		.macro = macro_table,
	};
	for (procmacro_t* m = macro.macro; m->name; m++) {
		ctx->max_priority = CBUILD_MAX(ctx->max_priority, m->priority);
	}
	cbuild_da_append(ctx, macro);
	return true;
}
typedef struct {
	enum {
		CHUNK_TEXT,
		CHUNK_MACRO,
		CHUNK_MACRO_RES,
	} type;
	cbuild_sv_t text;
	procmacro_t* macro;
	procmacro_args_t args; // Used only with CHUNK_MACRO
	procmacro_body_t body; // Used only with CHUNK_MACRO
} chunk_t;
typedef struct {
	chunk_t* data;
	size_t size;
	size_t capacity;
} chunks_t;
// NOTE: This would need a global store for files to allow cross-file usage
// BUG: This leaks memory. A lot. But this can be fixed later. For now I just
// want it to work. It is not a big deal to leak several megabytes per file.
bool pm_process(pm_ctx_t* ctx, const char* in, const char* out) {
	// Load file
	cbuild_sb_t file_sb = {0};
	if (!cbuild_file_read(in, &file_sb)) return false;
	cbuild_sv_t file = cbuild_sb_to_sv(file_sb);
	// Split file on blocks. Each '#pragma PROCM' is a block. Text between them are also put in blocks.
	size_t lnum = 1;
	chunks_t chunks = {0};
	cbuild_sv_t tmp = {.data = file.data, .size = 0};
	while (file.size > 0) {
		cbuild_sv_t line = cbuild_sv_chop_by_delim(&file, '\n');
		cbuild_sv_t linec = line;
		cbuild_sv_trim_left(&linec);
		// TODO: This is too rigid, but can be fixed later
		if (cbuild_sv_chop_prefix(&linec, cbuild_sv_from_lit("#pragma PROCM"))) {
			// Insert current chunk
			chunk_t ch = {0};
			ch.type = CHUNK_TEXT;
			ch.text = tmp;
			cbuild_da_append(&chunks, ch);
			// Parse macro call
			ch.type = CHUNK_MACRO;
			cbuild_sv_t name = cbuild_sv_chop_by_delim(&linec, '(');
			cbuild_sv_trim(&name);
			ch.text = name;
			ch.args.loc = lnum;
			while (linec.data[-1] != ')') { // This is always valid in this case
				cbuild_sv_t arg = cbuild_sv_chop_by_delim_any(&linec, ",)");
				cbuild_sv_trim(&arg);
				if (ch.args.size == 0 && arg.size == 0) break;
				cbuild_sv_t key = cbuild_sv_chop_by_delim(&arg, '=');
				if (key.data[0] != '.') {
					cbuild_log_error("Proc-macro: named srgument does not start ffrom '.'.");
					return false;
				}
				cbuild_sv_chop(&key, 1);
				cbuild_sv_trim(&key);
				cbuild_sv_trim(&arg);
				if (arg.data[0] == '"' || arg.data[0] == '\'') cbuild_sv_chop(&arg, 1);
				if (*cbuild_span_last(&arg) == '"' || *cbuild_span_last(&arg) == '\'') arg.size--;
				struct procmacro_arg_t a = {.key = key, .val = arg};
				cbuild_da_append(&ch.args, a);
			}
			// Parse decorator if necessary
			// BUG: This can break on invalid usage.
			// NOTE: This assumes that only one function/staruct starts/ends on a given line
			cbuild_span_foreach(ctx, macro) {
				for (procmacro_t* m = macro->macro; m->name; m++) {
					if (cbuild_sv_cmp(cbuild_sv_from_cstr(m->name), name) == 0) {
						ch.macro = m;
						if (m->decorator == DECORATOR_FUNCTION || m->decorator == DECORATOR_STRUCTURE) {
							cbuild_sv_t body = {.data = file.data};
							ch.body.loc = lnum + 1;
							uint64_t curly = 0;
							while (file.size > 0) {
								char c = cbuild_sv_chop(&file, 1).data[0];
								body.size++;
								if (c == '{') {
									curly |= 1ull << (UINT64_WIDTH - 1);
									curly++;
								} else if (c == '}') {
									curly--;
								} else if (c == '\n') {
									lnum++;
								}
								if (curly == (1ull << (UINT64_WIDTH - 1))) break;
							}
							body.size += cbuild_sv_chop_by_delim(&file, '\n').size; body.size++; lnum++;
							ch.body.text = body;
						}
						break;
					}
				}
				if (ch.macro != NULL) break;
			}
			if (ch.macro == NULL) {
				cbuild_log_error("Proc-macro: Invalid macro '"CBuildSVFmt"'.", CBuildSVArg(name));
				// BUG: Leaks memory
				return false;
			}
			// Push macro chunk
			cbuild_da_append(&chunks, ch);
			// Prepare for next line
			tmp.size = 0;
			tmp.data = file.data; // As we chopped before this is just at the start of next line
		} else {
			tmp.size += line.size;
			tmp.size++; // Newline
		}
		lnum++;
	}
	// Push leftover text as last chunk
	chunk_t ch = {0};
	ch.type = CHUNK_TEXT;
	ch.text = tmp;
	cbuild_da_append(&chunks, ch);
	// Loop over all priorities
	for (size_t priority = 0; priority <= ctx->max_priority; priority++) {
		// Loop over all macro chunk and evaluate macro for a given priority
		cbuild_span_foreach(&chunks, c) {
			if (c->type == CHUNK_MACRO) {
				if (c->macro->priority == priority) {
					cbuild_sb_t outbuff = {0};
					if (c->macro->decorator == DECORATOR_NONE) {
						((procmacro_dn_func)(c->macro->func))(c->args, &outbuff);
					} else if (c->macro->decorator == DECORATOR_STRUCTURE) {
						((procmacro_ds_func)(c->macro->func))(c->args, c->body, &outbuff);
					} else if (c->macro->decorator == DECORATOR_FUNCTION) {
						((procmacro_df_func)(c->macro->func))(c->args, c->body, &outbuff);
					} else {
						CBUILD_UNREACHABLE("Proc-macro: Invalid decorator type.");
					}
					c->text = cbuild_sb_to_sv(outbuff);
					c->type = CHUNK_MACRO_RES;
				}
			}
		}
	}
	// Reconstruct file using text chunks and expanded macro
	cbuild_sb_t outbuff = {0};
	cbuild_sb_appendf(&outbuff, "#line 1 \"%s\"\n", in);
	cbuild_span_foreach(&chunks, c) {
		if (c->type == CHUNK_TEXT) {
			cbuild_sb_append_sv(&outbuff, c->text);
		} else if (c->type == CHUNK_MACRO_RES) {
			cbuild_sb_append_sv(&outbuff, c->text);
		} else if (c->type == CHUNK_MACRO) {
			CBUILD_UNREACHABLE("No unevaluated macro chunks should be left after evaluation.");
		}
	}
	if (!cbuild_file_write(out, &outbuff)) return false;
	cbuild_da_clear(&outbuff);
	cbuild_da_clear(&chunks);
	return true;
}
