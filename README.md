# Plainroot Designer

Plainroot Designer is a UI and interaction design application in the optional
[Plainroot Dev Tools workspace](https://github.com/LineageWorks/plainroot-devtools).

Use **Add widget** or the toolbar menu to open the searchable palette. Compose
labels, text fields, switches, buttons, and Markdown slots with rows, columns,
padding, vertical scroll areas, adaptive grids, and responsive branches. Select
a layout to add a child, or drag between the outline and preview to move a
widget before or into another item. **Move up** and **Move down** reorder
siblings. Each drop is one undoable edit.

Select a widget in Preview to reveal **Inspect** and **Delete widget** in a
floating toolbar. Press Enter on an outline row to open the inspector with
the keyboard. The saved JSON holds the hierarchy, order, properties, and
stable IDs. Older flat designs open under a column and save in version 2.

Use **Preview** and **Code** at the end of the workspace toolbar to switch
between the rendered layout and the selectable C++ and Lua output. In Preview,
the toolbar shows the layout's
logical dimensions. Use the **Viewport size** icon to choose Phone,
Tablet, Laptop, or **Custom…**. Custom opens width and height fields that
collapse after you apply the size. Use **Rotate viewport** to swap the
dimensions. The **Zoom** menu offers 25% through 200% and **Fit to window**.
Scaling the preview preserves the selected logical dimensions and layout.
The preview scrolls when the page is larger than the available workspace.

Use the **View settings** gear to control widget outlines in the side sheet.
The sheet overlays the end of the workspace, so the preview keeps its current
size and remains interactive where visible. Close it with the close button or
Escape while it has keyboard focus. **Widgets** opens the palette and outline
beside the canvas on wider windows and in place of the canvas on compact windows.

The [Designer roadmap](docs/roadmap.md) covers the IDE integration, additional
widgets, project import, and MCP edits.

## Build and run

Configure with `plainroot-toolkit`, `plainroot-ui` 0.34.14 or later, `plainroot-core`,
`plainroot-i18n`, and `nlohmann_json` available through `pkg-config`. The optional
`plainroot-ui-mdviewer` package enables the native Markdown preview. The tests
also load exported Lua in a native host when `plainroot-toolkit-lua` is installed.

```sh
meson setup build
meson compile -C build
meson test -C build --print-errorlogs
./build/plainroot-designer tests/settings.json
```

Use **File → Save As** to edit a copy of the settings sample, or **File → New**
to author an empty form. **File → Close** closes the design. **File → Exit**
quits Designer. Both ask before discarding unsaved changes. **Edit** provides
Undo and Redo, and **Help → About** shows the installed version.

Use Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Shift+S, Ctrl+W, and Ctrl+Q for file commands.
Use Ctrl+Z and Ctrl+Shift+Z to undo and redo.

The installed app includes German, Russian, Arabic, and Hebrew
catalogs. To use catalogs directly from the build tree, set
`PLAINROOT_I18N_LOCALE_DIR` to the absolute path of `build/po`.

## Export

In **Code**, select **C++** or **Lua** and choose **Export…** in the toolbar.
The CLI also generates both views without a display connection.

```sh
plainroot-designer --export-cpp tests/settings.json settings.hpp
plainroot-designer --export-lua tests/settings.json settings.ui.lua
```

C++ output is an includable header. Its `Host` supplies action, binding, and
slot callbacks and outlives the generated widget tree. Define
`PLAINROOT_GENERATED_VIEW_NAMESPACE` before including a generated header to
give it an application-specific namespace. Lua output is a declarative view
for the Toolkit Lua adapter. In both targets, the host mounts a native widget
when it resolves a named Markdown slot. See the
[generator host test](tests/generated_view_test.cpp) for both integration paths.

## License

GNU General Public License version 3 or later. See [LICENSE](LICENSE).
