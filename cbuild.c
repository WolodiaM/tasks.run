//! Build script for tasks.run
//! License: GPL-3.0-or-later
// Includes
#define CBUILD_SELFREBUILD_ARGS CBUILD_CARGS_WARN, CBUILD_CARGS_DEBUG_GDB, "-Wl,--export-dynamic"
#define CBUILD_LOG_MIN_LEVEL CBUILD_LOG_TRACE
#include "include/cbuild.h"
#include "src/procmacro.h"
// Configuration and globals
#define BUILD_DIR "build"
#define CACHE_DIR BUILD_DIR"/cache"
#define LIBS_DIR "include"
bool force_recomp = false;
// Helpers
bool build_lib(cbuild_cmd_t* cmd, cbuild_proclist_t* procs,  const char* file, const char* define) {
	const char* src = cbuild_temp_sprintf(LIBS_DIR"/%s", file);
	const char* dst = cbuild_temp_sprintf(CACHE_DIR"/%s.o", file);
	int res = cbuild_compare_mtime(dst, src);
	if (!force_recomp && res == 0) return true;
	if (res < 0) return false;
	cbuild_da_append(cmd, CC);
	cbuild_da_append_many(cmd, CBUILD_CARGS_WARN);
	cbuild_da_append(cmd, CBUILD_CARGS_DEBUG_GDB);
	cbuild_da_append(cmd, "-O3");
	cbuild_da_append(cmd, CBUILD_CARGS_STD("gnu99"));
	cbuild_da_append(cmd, CBUILD_CARGS_DEFINE_TEMP(define));
	cbuild_da_append(cmd, "-xc");
	cbuild_da_append(cmd, "-march=x86-64-v2");
	cbuild_da_append(cmd, "-c");
	cbuild_da_append(cmd, src);
	cbuild_da_append_many(cmd, "-o", dst);
	if (!cbuild_cmd_run(cmd, .procs = procs)) return false;
	return true;
}
bool cache_walker(cbuild_dir_walk_func_args_t args) {
	cbuild_sv_t path = cbuild_sv_from_cstr(args.path);
	if (!cbuild_sv_suffix(path, cbuild_sv_from_lit(".o"))) return true;
	cbuild_da_append((cbuild_cmd_t*)args.context, cbuild_temp_strdup(args.path));
	return true;
}
// Buildscript
int main(int argc, char** argv) {
	cbuild_selfrebuild(argc, argv);
	if (argc > 1 && strcmp(argv[1], "--force") == 0) force_recomp = true;
	pm_ctx_t pmctx = {0};
	cbuild_arena_base_malloc(&pmctx.buffer, CBUILD_TEMP_ARENA_SIZE);
	if (!pm_load_macro(&pmctx, "src/pm_subcmd.c",
			BUILD_DIR"/pm_subcmd.so", .force = force_recomp)) return 1;
	if (argc > 1 && strcmp(argv[1], "--preprocess") == 0) {
		if (!pm_queue_file(&pmctx, "src/tasks.c", BUILD_DIR"/tasks.pm.c", false)) return 1;
		if (!pm_run(&pmctx)) return 1;
		return 0;
	}
	cbuild_cmd_t cmd = {0};
	cbuild_proclist_t procs = {0};
	// Create build dir
	cbuild_log_trace("Prebuilding libs if needed.");
	if (!cbuild_dir_check(BUILD_DIR)) if (!cbuild_dir_create(BUILD_DIR)) return 1;
	if (!cbuild_dir_check(CACHE_DIR)) if (!cbuild_dir_create(CACHE_DIR)) return 1;
	if (!build_lib(&cmd, &procs,"cbuild.h", "CBUILD_IMPLEMENTATION")) return 1;
	if (!build_lib(&cmd, &procs,"ts-highlight.h", "TSHL_IMPLEMENTATION")) return 1;
	if (!build_lib(&cmd, &procs,"ts-highlight-print.h", "TSHL_PRINT_IMPLEMENTATION")) return 1;
	// Preprocess main app with proc-macro
	cbuild_log_trace("Preprocess main application.");
	if (!pm_queue_file(&pmctx, "src/tasks.c", BUILD_DIR"/tasks.pm.c", false)) return 1;
	if (!pm_run(&pmctx)) return 1;
	// Build main app
	cbuild_log_trace("Building main application.");
	cbuild_da_append(&cmd, CC);
	cbuild_da_append_many(&cmd, CBUILD_CARGS_WARN);
	cbuild_da_append(&cmd, CBUILD_CARGS_DEBUG_GDB);
	cbuild_da_append(&cmd, "-O3");
	cbuild_da_append(&cmd, CBUILD_CARGS_STD("gnu23"));
	cbuild_da_append(&cmd, "-Iinclude/");
	cbuild_da_append(&cmd, "--embed-dir=docs/");
	cbuild_da_append(&cmd, "-march=x86-64-v2");
	cbuild_da_append(&cmd, "-c");
	cbuild_da_append(&cmd, BUILD_DIR"/tasks.pm.c");
	cbuild_da_append_many(&cmd, "-o", CACHE_DIR"/tasks.o");
	if (!cbuild_cmd_run(&cmd, .procs = &procs)) return 1;
	// Wait on all compilations
	cbuild_procs_wait(procs);
	// Link objects
	cbuild_log_trace("Linking final executable.");
	cbuild_da_append(&cmd, CC);
	cbuild_da_append(&cmd, CBUILD_CARGS_DEBUG_GDB);
	cbuild_da_append(&cmd, CBUILD_CARGS_LIBINCLUDE("tree-sitter"));
	cbuild_da_append(&cmd, CBUILD_CARGS_LIBINCLUDE("pcre2-8"));
	cbuild_da_append(&cmd, "-march=x86-64-v2");
	if (!cbuild_dir_walk(CACHE_DIR, cache_walker, .context = &cmd)) return false;
	cbuild_da_append_many(&cmd, "-o", "tasks.run");
	if (!cbuild_cmd_run(&cmd)) return 1;
	cbuild_da_clear(&cmd);
	return 0;
}
#include "src/procmacro.c"
#define CBUILD_IMPLEMENTATION
#include "include/cbuild.h"
