# Plainroot Designer

Plainroot Designer is a UI and interaction design application in the optional
[Plainroot Dev Tools workspace](https://github.com/LineageWorks/plainroot-devtools).

The first milestone composes and saves an editable Plainroot settings form,
reopens it, and previews the result at different widths with native Toolkit
widgets. The Designer will generate C++ and declarative Lua views, with the IDE
as the first application to use a generated shell. The
[Designer roadmap](docs/roadmap.md) covers the live preview, generated code view,
independent widgets, project import, and MCP edits.

## Configure

Run `meson setup build` with `plainroot-toolkit` available through `pkg-config`.
The initial checkout contains the Meson project and dependency check.

## License

GNU General Public License version 3 or later. See [LICENSE](LICENSE).
