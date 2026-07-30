// TODO: Extract this and ctok as a standalone library
#include "src/procmacro.h"
#include "src/procmacro.c"
const char* pm_ch_type_as_str(int t) {
	if (t == PM_CHUNK_TEXT) return "TEXT";
	else if (t == PM_CHUNK_MACRO) return "MACRO";
	else if (t == PM_CHUNK_MACRO_RES) return "RESOLVED MCRO";
	else if (t == PM_CHUNK_FILE) return "FILE";
	else return "INVALID";
}
// procmacro_t MACRO[] = {
// 	PROCMACRO("foo", (void*)1, 0),
// 	PROCMACRO("bar", (void*)2, 0,
// 		PM_ARG("foo", .positional = true, .type = PM_ARG_TOKEN),
// 		PM_ARG("bar", .positional = true, .optional = true, .type = PM_ARG_QUOTE),
// 		PM_ARG("baz", .positional = true, .optional = true),
// 		PM_ARG("nfoo"),
// 		PM_ARG("nbar", .optional = true),
// 		PM_ARG("nbaz", .optional = true)),
// 	PROCMACRO("baz", (void*)3, 0, PM_ARG("dsl", .positional = true, .type = PM_ARGS_RAW)),
// 	PM_END(),
// };
procmacro_t MACRO[] = {
	PROCMACRO("subcmd_table", (void*)1, 1, PM_DEC_NONE),
	PROCMACRO("subcmd", (void*)2, 0, PM_DEC_FUNC,
		PM_ARG("name"), PM_ARG("desc")),
	PM_END(),
};
int main(int argc, char** argv) {
	cbuild_shift_expect(argc, argv, "Program name is expected to be argv[0].\n");
	const char* fname = cbuild_shift_expect(argc, argv, "File name is expected to be argv[1].\n");
	pm_ctx_t ctx = {0};
	cbuild_arena_base_malloc(&ctx.buffer, CBUILD_TEMP_ARENA_SIZE);
	cbuild_da_append(&ctx.macro, MACRO); ctx.max_priority = 0;
	pm_queue_file(&ctx, fname, "out.c", false);
	cbuild_span_foreach(&ctx.chunks, c) {
		printf("---\n");
		printf("Type: %s\n", pm_ch_type_as_str(c->type));
		if (c->type == PM_CHUNK_TEXT || c->type == PM_CHUNK_MACRO_RES) {
			printf("Text:\n");
			printf(CBuildSVFmt"\n", CBuildSVArg(c->text));
		} else if (c->type == PM_CHUNK_FILE) {
			printf(CBuildSVFmt" -> "CBuildSVFmt" %s\n",
				CBuildSVArg(c->in), CBuildSVArg(c->out), c->force ? "force" : "");
		} else if (c->type == PM_CHUNK_MACRO) {
			printf("Name: "CBuildSVFmt"\n", CBuildSVArg(c->macro->name));
			printf("Loc: "CBuildSVFmt":%zu:%zu\n",
				CBuildSVArg(c->args.loc.file), c->args.loc.line, c->args.loc.column);
			printf("Args:\n");
			cbuild_span_foreach(&c->args, a) {
				printf("\t"CBuildSVFmt": "CBuildSVFmt"\n",
					CBuildSVArg(a->name), CBuildSVArg(a->val));
			}
			if (c->body.text.size > 0) {
				printf("Body loc: "CBuildSVFmt":%zu:%zu\n",
					CBuildSVArg(c->body.loc.file), c->body.loc.line, c->body.loc.column);
				printf("Body:\n");
				printf(CBuildSVFmt"\n", CBuildSVArg(c->body.text));
			}
		}
		printf("---\n");
	}
	return 0;
}
#define CBUILD_IMPLEMENTATION
#include "include/cbuild.h"
