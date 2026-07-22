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
		pattern = "cbuild.h",
		CFG = {
			linter = {
				args = pc.extend({
					"-DCBUILD_IMPLEMENTATION",
				}),
			},
		},
	},
	{
		pattern = "tasks.c",
		CFG = {
			ctags = {
				check = true,
			},
			linter = {
				args = pc.extend({
					"-DTSHL",
				}),
			},
		},
	},
};
