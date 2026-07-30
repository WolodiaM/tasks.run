//! Proc macro to generate subcommands table.
//! License: GPL-3.0-or-later
#include "procmacro.h"
struct {
	struct subcmd_t {
		cbuild_sv_t name;
		cbuild_sv_t desc;
		cbuild_sv_t fname;
	}* data;
	size_t size;
	size_t capacity;
} subcmds = {0};
bool expand_subcmd_table(pm_args_t args, cbuild_sb_t* out) {
	pm_adjust_loc(out, args.loc);
	cbuild_sb_appendf(out, "size_t SUBCOMMANDS_SIZE = %zu;\n", subcmds.size);
	pm_adjust_loc(out, args.loc);
	cbuild_sb_append_cstr(out, "struct subcmd_t SUBCOMMANDS[] = {\n");
	cbuild_span_foreach(&subcmds, cmd) {
		cbuild_sb_append_cstr(out, "  {\n");
		cbuild_sb_appendf(out, "    .name = \""CBuildSVFmt"\",\n", CBuildSVArg(cmd->name));
		cbuild_sb_appendf(out, "    .desc = \""CBuildSVFmt"\",\n", CBuildSVArg(cmd->desc));
		cbuild_sb_appendf(out, "    .fn = "CBuildSVFmt",\n", CBuildSVArg(cmd->fname));
		cbuild_sb_append_cstr(out, "  },\n");
	}
	cbuild_sb_append_cstr(out, "};\n");
	args.loc.line++;
	pm_adjust_loc(out, args.loc);
	// pm_adjust_loc(out, args.loc + 1);
	return true;
}
bool expand_subcmd(pm_args_t args, pm_body_t body, cbuild_sb_t* out) {
	// Extract arguments
	cbuild_sv_t name = pm_get_arg(&args, cbuild_sv_from_lit("name"));
	if (!name.data) {
		cbuild_log_error("Proc-macro 'subcmd' requires argument 'name'.");
		return false;
	}
	cbuild_sv_t desc = pm_get_arg(&args, cbuild_sv_from_lit("desc"));
	if (!desc.data) {
		cbuild_log_error("Proc-macro 'subcmd' requires argument 'desc'.");
		return false;
	}
	// Parse body
	cbuild_sv_t bodyc = body.text;
	cbuild_sv_trim_left(&bodyc);
	cbuild_sv_t token = cbuild_sv_chop_by_delim(&bodyc, ' ');
	cbuild_sv_trim_left(&bodyc);
	while (bodyc.data[-1] != '(') { // This is always valid in this case
		token = cbuild_sv_chop_by_delim_any(&bodyc, " (");
		cbuild_sv_trim_left(&bodyc);
	}
	while (token.data[0] == '*') cbuild_sv_chop(&token, 1);
	// Create and store subcommand description
	struct subcmd_t cmd = { .name = name, .desc = desc, .fname = token };
	cbuild_da_append(&subcmds, cmd);
	// Append function back
	pm_adjust_loc(out, body.loc);
	cbuild_sb_append_sv(out, body.text);
	return true;
}
procmacro_t MACRO[] = {
	PROCMACRO("subcmd_table", expand_subcmd_table, 1, PM_DEC_NONE),
	PROCMACRO("subcmd", expand_subcmd, 0, PM_DEC_FUNC,
		PM_ARG("name"), PM_ARG("desc")),
	PM_END(),
	// {
	// 	.name = "subcmd_table",
	// 	.func = expand_subcmd_table,
	// 	.decorator = DECORATOR_NONE,
	// 	.args = (const char*[]){NULL},
	// 	.priority = 1,
	// },
	// {
	// 	.name = "subcmd",
	// 	.func = expand_subcmd,
	// 	.decorator = DECORATOR_FUNCTION,
	// 	.args = (const char*[]){"name", "desc", NULL},
	// 	.priority = 0,
	// },
	// {NULL},
};
