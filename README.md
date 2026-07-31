# Small tasks manager

Task manager that use directory with files as a source of trust. It allows to view (or edit) tasks even outside of this tool. In general, it is usefull because it can properly index all tasks, but for a quick edit if you know which task you need to modify it is not even required.

## Features

- Full support for Markdown.
- Support for `yaml` metadata block.
- Timestamp for each task.
- Support for advanced filtering.

## How to use

1. Create some base directory for tasks (e.g., `./tasks/`).
2. Run `./tasks.run new` to create new task. You will be prompted with your `$EDITOR`. You will see partially-written markdown file. It will contain default priority value, status would be set to open and some dummy header would be created. You can add tags (as a `tags` array in metadata), you can change header or you can write some text in it. When you are done just write and close file. This is it, you have just created new task.\
3. Then you can list all your tasks using `./tasks.run ls` (you may add `-f <filter dsl>` flag after `ls` to list only tasks matching some filters).
4. Then you may want to edit or close some tasks (closing is just editing and setting status to `closed`). For this you can use `./tasks.run edit`. But this will try to edit each task available. You can use `-i <id>` flag to just edit one specific task. ID is just a directory name (which in turn is a simple timestamp in UTC).
5. You may also list all files in a directory of a task using `./tasks.run dir`. Same as `ls` or `ls` it support `-f` and `-i` flags to select only subset of a full tasks list.
6. If you need to simply view task and does not want to open your editor for this you may use simple `./tasks.run cat` (it also supports `-i` and `-f` flags), which would print task file highlighted using tree-sitter. It expects NeoVim installed and tree-sitter for markdown properly setup as it would use queries from it. If you does not have treesitter it would use `${XDG_CONFIG_HOME:-$HOME/.config}/tasks.run/queries/<lang>/` for queries (and would look for `highlights.scm` and `injections.scm` there) and `${XDG_CONFIG_HOME:-$HOME/.config}/tasks.run/parser/<lang>.so` as a parser. This tool will never modify any files in specified directories and expect user to pre-fill them with valid content.
7. Additionally you may use `./tasks.run tags` which will list all tags available. This subcommand does not support any extra arguments.
8. If you need to work with some extra files in a task folder you would need to do this manually.

## How it works

Some base directory is specified. It contains list of [tasks](docs/task-format-spec.txt). Each tasks is a folder and one markdown file. Optionally task may contain any additional files. On startup all of these files are parsed and loaded into in-memory task list. Then tool loops over this list and if filter matches does some operation on it. Filters are implemented as a [custom stack-based DSL](docs/filter-dsl-spec.txt) to allow some complex filtering.

## License

GPL-3.0-or-later
