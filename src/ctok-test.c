// TODO: Extract this and ctok as a standalone library
#include "src/procmacro.h"
#include "src/procmacro.c"
int main(int argc, char** argv) {
	cbuild_shift_expect(argc, argv, "Program name is expected to be argv[0].\n");
	const char* fname = cbuild_shift_expect(argc, argv, "File name is expected to be argv[1].\n");
	cbuild_sb_t file = {0};
	if (!cbuild_file_read(fname, &file)) return 1;
	cbuild_sv_t text = cbuild_sb_to_sv(file);
	struct pm_ctok_t ctok = {0};
	while (ctok.idx < text.size) {
		int next = pm_ctok_next(&text, &ctok);
		if (next == -1) {
			printf("ERROR\n");
			return 1;
		}
		char ch = (char)next;
		if (ch == '\n') {
			printf(CBUILD_TERM_FG(CBUILD_TERM_BLUE)"%04zu"CBUILD_TERM_RESET
				" - '"CBUILD_TERM_FG(CBUILD_TERM_YELLOW)"\\n"CBUILD_TERM_RESET
				"': %s["CBUILD_TERM_FG(CBUILD_TERM_GREEN)"%d"CBUILD_TERM_RESET
				"]("CBUILD_TERM_FG(CBUILD_TERM_MAGENTA)"0b%01b"CBUILD_TERM_RESET")\n",
				ctok.idx - 1, pm_ctok_mode_name[ctok.mode], ctok.extra, ctok.flags);
		} else if (ch == '\t') {
			printf(CBUILD_TERM_FG(CBUILD_TERM_BLUE)"%04zu"CBUILD_TERM_RESET
				" - '"CBUILD_TERM_FG(CBUILD_TERM_YELLOW)"\\t"CBUILD_TERM_RESET
				"': %s["CBUILD_TERM_FG(CBUILD_TERM_GREEN)"%d"CBUILD_TERM_RESET
				"]("CBUILD_TERM_FG(CBUILD_TERM_MAGENTA)"0b%01b"CBUILD_TERM_RESET")\n",
				ctok.idx - 1, pm_ctok_mode_name[ctok.mode], ctok.extra, ctok.flags);
		} else {
			printf(CBUILD_TERM_FG(CBUILD_TERM_BLUE)"%04zu"CBUILD_TERM_RESET
				" - '"CBUILD_TERM_FG(CBUILD_TERM_YELLOW)"%c"CBUILD_TERM_RESET
				"':  %s["CBUILD_TERM_FG(CBUILD_TERM_GREEN)"%d"CBUILD_TERM_RESET
				"]("CBUILD_TERM_FG(CBUILD_TERM_MAGENTA)"0b%01b"CBUILD_TERM_RESET")\n",
				ctok.idx - 1, ch, pm_ctok_mode_name[ctok.mode], ctok.extra, ctok.flags);
		}
	}
	return 0;
}
#define CBUILD_IMPLEMENTATION
#include "include/cbuild.h"
