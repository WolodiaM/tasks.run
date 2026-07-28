//! Header for rust-like proc-macro.
//! License: GPL-3.0-or-later
#include "../include/cbuild.h"
#pragma once
// TODO: Add to CBuild
bool cbuild_sv_chop_prefix(cbuild_sv_t* sv, cbuild_sv_t prefix);
cbuild_sv_t cbuild_sv_chop_by_delim_any(cbuild_sv_t* sv, const char* chars);
// Proc-macro API
// BUG: 'loc' is just a size_t, it probably need to store both file and line (and maybe column)
typedef struct {
	struct procmacro_arg_t {
		cbuild_sv_t key;
		cbuild_sv_t val;
	}* data;
	size_t size;
	size_t capacity;
	size_t loc; // Line of procmacro
} procmacro_args_t;
typedef struct {
	cbuild_sv_t text;
	size_t loc; // Line of body
} procmacro_body_t;
typedef bool (*procmacro_dn_func)(procmacro_args_t args, cbuild_sb_t* out);
typedef bool (*procmacro_df_func)(procmacro_args_t args, procmacro_body_t body, cbuild_sb_t* out);
typedef bool (*procmacro_ds_func)(procmacro_args_t args, procmacro_body_t body, cbuild_sb_t* out);
typedef struct {
	const char* name;
	void* func;
	const char** args;
	enum {
		DECORATOR_NONE,
		DECORATOR_STRUCTURE,
		DECORATOR_FUNCTION,
	} decorator;
	size_t priority;
} procmacro_t;
cbuild_sv_t pm_get_arg(procmacro_args_t* args, cbuild_sv_t key);
void pm_adjust_loc(cbuild_sb_t* sb, size_t loc);
// Build system API
typedef struct {
	struct pm_macro_t {
		const char* file;
		const char* cache;
		void* handle;
		procmacro_t* macro;
	}* data;
	size_t size;
	size_t capacity;
	size_t max_priority;
} pm_ctx_t;
bool pm_load_macro(pm_ctx_t* ctx, const char* file, const char* cache, bool force);
// TODO: To work with multiple files I need to allow this function to take more
// files at once for both input and output, and then I would need to concatenate
// files (with markers on where to split), then process as one huge file (proper
// priorities need this) and then recombine chunks into files.
bool pm_process(pm_ctx_t* ctx, const char* in, const char* out);
