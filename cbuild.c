//! Build script for tasks.run
//! License: GPL-3.0-or-later
#define CBUILD_IMPLEMENTATION
#define CBUILD_LOG_MIN_LEVEL CBUILD_LOG_TRACE
#include "include/cbuild.h"
#define BUILD_DIR "build"
#define CACHE_DIR BUILD_DIR"/cache"
#define LIBS_DIR "include"
bool build_lib(cbuild_cmd_t* cmd, cbuild_proclist_t* procs,  const char* file, const char* define) {
	const char* src = cbuild_temp_sprintf(LIBS_DIR"/%s", file);
	const char* dst = cbuild_temp_sprintf(CACHE_DIR"/%s.o", file);
	int res = cbuild_compare_mtime(dst, src);
	if (res == 0) return true;
	if (res < 0) return false;
	cbuild_da_append(cmd, CC);
	cbuild_da_append_many(cmd, CBUILD_CARGS_WARN);
	cbuild_da_append(cmd, CBUILD_CARGS_DEBUG_GDB);
	cbuild_da_append(cmd, "-O3");
	cbuild_da_append(cmd, "-std=gnu23");
	cbuild_da_append(cmd, CBUILD_CARGS_DEFINE_TEMP(define));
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
int main(int argc, char** argv) {
	cbuild_selfrebuild(argc, argv);
	cbuild_cmd_t cmd = {0};
	cbuild_proclist_t procs = {0};
	// Create build dir
	if (!cbuild_dir_check(BUILD_DIR)) if (!cbuild_dir_create(BUILD_DIR)) return 1;
	if (!cbuild_dir_check(CACHE_DIR)) if (!cbuild_dir_create(CACHE_DIR)) return 1;
	if (!build_lib(&cmd, &procs,"cbuild.h", "CBUILD_IMPLEMENTATION")) return 1;
	if (!build_lib(&cmd, &procs,"ts-highlight.h", "TSHL_IMPLEMENTATION")) return 1;
	if (!build_lib(&cmd, &procs,"ts-highlight-print.h", "TSHL_PRINT_IMPLEMENTATION")) return 1;
	// Build main app
	cbuild_da_append(&cmd, CC);
	cbuild_da_append_many(&cmd, CBUILD_CARGS_WARN);
	cbuild_da_append(&cmd, CBUILD_CARGS_DEBUG_GDB);
	cbuild_da_append(&cmd, "-O3");
	cbuild_da_append(&cmd, "-std=gnu23");
	cbuild_da_append(&cmd, "-Iinclude/");
	cbuild_da_append(&cmd, "--embed-dir=docs/");
	cbuild_da_append(&cmd, "-c");
	cbuild_da_append(&cmd, "src/tasks.c");
	cbuild_da_append_many(&cmd, "-o", "build/tasks.o");
	if (!cbuild_cmd_run(&cmd, .procs = &procs)) return 1;
	// Wait on all compilations
	cbuild_procs_wait(procs);
	// Link objects
	cbuild_da_append(&cmd, CC);
	cbuild_da_append(&cmd, CBUILD_CARGS_DEBUG_GDB);
	cbuild_da_append(&cmd, CBUILD_CARGS_LIBINCLUDE("tree-sitter"));
	cbuild_da_append(&cmd, CBUILD_CARGS_LIBINCLUDE("pcre2-8"));
	if (!cbuild_dir_walk(CACHE_DIR, cache_walker, .context = &cmd)) return false;
	cbuild_da_append(&cmd, "build/tasks.o");
	cbuild_da_append_many(&cmd, "-o", "tasks.run");
	cbuild_da_clear(&cmd);
	return 0;
}
