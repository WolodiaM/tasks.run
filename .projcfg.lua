local pc = require("projcfg");
return {
	{
		CFG = {
			ctags = {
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
				}),
			},
		},
	},
};
