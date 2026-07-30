local pc = require("projcfg");
return {
	{
		CFG = {
			ctags = {
				exclude = { "build/*", "docs/*", "tasks/*", "*.md", "*.json" },
				kinds = { c = "+px" },
				map = { c = { "+.h" } },
			},
		},
	},
	{
		pattern = ".*%.[ch]",
		CFG = {
			linter = {
				args = {
					"-xc",
					"-std=gnu99",
					"-Wall",
					"-Wextra",
					"-Wno-comments",
					"-Wconversion",
					"-Wcast-align",
					"-Wvla",
					"-Wno-override-init",
					"-Wshadow",
					"-Wno-pragma-once-outside-header",
					"-Wno-unknown-pragmas",
				},
			},
		},
	},
	{
		pattern = "include/cbuild.h",
		CFG = {
			linter = {
				args = pc.extend({
					"-DCBUILD_IMPLEMENTATION",
				}),
			},
		},
	},
	{
		pattern = "include/ts-highlight.h",
		CFG = {
			linter = {
				args = pc.extend({
					"-DTSHL_IMPLEMENTATION",
				}),
			},
		},
	},
	{
		pattern = "include/ts-highlight-print.h",
		CFG = {
			linter = {
				args = pc.extend({
					"-DTSHL_PRINT_IMPLEMENTATION",
				}),
			},
		},
	},
	{
		pattern = "src/.*%.[ch]",
		CFG = {
			ctags = {
				check = true,
			},
			linter = {
				args = pc.extend({
					"-std=gnu23",
					"-Iinclude/",
					"--embed-dir=docs/",
					-- Required for custom preprocessor
					"-DLAMBDA(...)=NULL",
					"-DLAMBDA_PLACEMENT(...)=",
				}),
			},
		},
	},
	{
		pattern = "src/tasks.c",
		CFG = {
			linter = {
				pp = {
					cmd = { "./cbuild.run", "--preprocess", },
					out = "build/tasks.pm.c",
				},
			},
		},
	},
};
