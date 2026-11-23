# Plainroot Designer

Plainroot Designer is a UI and interaction design application in the optional
[Plainroot Dev Tools workspace](https://github.com/LineageWorks/plainroot-devtools).

The first milestone composes and saves an editable Plainroot settings form,
reopens it, and previews the result at different widths with native Toolkit
widgets. Later milestones add reviewable MCP edit proposals and one-way export
to the toolkit's declarative Lua view format. The designer owns the editable
document and its validation. See the
[agentic applications roadmap](https://github.com/LineageWorks/plainroot-docs/blob/main/plainroot-agentic-apps-roadmap.md).

## Configure

Run `meson setup build` with `plainroot-toolkit` available through `pkg-config`.
The initial checkout contains the Meson project and dependency check.

## License

GNU General Public License version 3 or later. See [LICENSE](LICENSE).
