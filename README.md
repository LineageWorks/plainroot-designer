# Plainroot Designer

Plainroot Designer is a UI and interaction design application in the optional
[Plainroot Dev Tools workspace](https://github.com/LineageWorks/plainroot-devtools).

The welcome screen offers **New application** and **Open…**. The window
header shows the current design and a Close action that prompts before
discarding unsaved edits. Hyprland sessions that expose window controls
also offer a floating-mode toggle.

Use **File → Open Settings example** to start with an editable Settings form.
The form opens as an untitled design. **Save** asks where to write your copy.

Use **Add widget** or the toolbar menu to open the searchable palette. Compose
labels, wrapping paragraphs, single-line text fields, multiline text areas,
switches, dropdowns, buttons, and Markdown slots with rows, columns,
padding, vertical scroll areas, adaptive grids, and responsive branches. Select
a layout to add a child. Drag a widget in Preview or Blueprint and use the
placement guide to drop it before, inside, or after another widget.
To move a selected widget by keyboard, open **Edit → Move widget…**, choose a
destination, then tab to **Move** and press Enter. **Move up** and **Move down**
reorder siblings. Each move or drop is one undoable edit.

Select a widget in Preview to reveal **Inspect** and **Delete widget** in a
floating toolbar. An opened empty design focuses **Add widget**. Adding a
widget focuses its new outline row when the panel is visible. Press Enter
there to open Properties. **Apply properties** commits the fields as one
undoable edit. Closing Properties, opening Code, or resizing keeps the draft.
Before switching to another widget or application view, choose **Keep editing**
to return to Properties or **Discard** to continue. Use **Discard property
edits** in Properties to reset its fields. The saved JSON holds the hierarchy,
order, applied properties, and stable IDs. Older flat designs open under a
column and save in version 2.
Sliders and number steppers can share a numeric binding, and required text
fields carry their own validation messages. Use **Native slot** to reserve a
named region for the application to fill. **Workspace tree**, **Editor pane**,
and **Canvas** use the same named slot contract and show sample content in
Designer. Select a **Slot preview** to change the sample, and use **Sample
editor text** to set the Editor pane contents. The Tree expands its sample
folder on demand. The generated host supplies the actual widget and its data.
For a text area, set the initial text, placeholder, visible line count, and
maximum UTF-8 bytes in **Properties**.

Search and password fields take an accessible caption, a placeholder, a byte
limit, and an optional **Enter action ID**. Search fields can have initial
text. Password fields start empty and mask text at runtime. Enter dispatches
the named command through the host. The host can read the input through its
string binding.

Add a **Form field** for a labeled input with supporting text. Set
**Input type** to a text field or text area, then select its child in the
outline to edit the input. The form supplies the accessible name. Leave
**Required field message** empty for optional input. With a message and an
empty sample, Preview shows the validation error. The installed host starts
with supporting text and displays errors on validation. Switching to a
single-line input retains compatible text and uses its default byte limit.

Add a **Split button** when a primary command has related options. Set
**Action ID** for the leading segment and **Secondary action ID** for the
trailing segment. In generated views, Enter or Space activates the primary
command and Down opens the secondary options. The host owns the menu or
other surface opened by the secondary command.

Use **Assist chip** and **Suggestion chip** for named commands. A **Filter
chip** has an initial selection, an optional checkmark, and a boolean
binding. An **Input chip** sends its named action when the user activates
the trailing close target or presses Enter, Space, Backspace, or Delete
while focused. The host decides whether to remove the represented value.

Use **Pagination** for results the host loads page by page. Set **Page
count**, **Initial page index** (zero-based), and the button labels. Use a
**Carousel** for authored content, with one slide per direct child. Set
**Initial page** in the inspector and select a slide in the outline to
inspect it in Preview. Both components have a **Page binding**. Generated
hosts use the binding to retrieve the native widget and observe page changes.

Dropdowns, radio groups, list boxes, and button groups share an options
editor. Use **Option to edit** to choose a row. Edit its label and
value, then select **Update option** before choosing another row. Button groups
also offer a bundled **Option icon** that follows the reading direction. The option
toolbar adds, removes, and reorders rows. **Initial option** sets the first
selection for Preview and the generated views. **Apply properties** commits
the option edits together as one undo step. The generated hosts receive the
selected integer value. Moving an option keeps its value and translation
context.

Use **Divider orientation** for a horizontal rule between rows or a vertical
rule between columns. Add a **Callout** and put a Label or Paragraph inside
it. **Callout tone** sets the accent, and the child text communicates the
message.

The palette has vertical, horizontal, and two-axis scroll areas. Add one
child to each area, such as a column or a row. In **Properties**, set the
preferred scroll viewport dimensions, or use zero for automatic sizing.
A two-axis area can also hold an exact content extent. Set both fixed
content dimensions or leave both at zero for content-sized layout.
In the generated view, Tab to an overflowing horizontal or two-axis area.
Page Up and Page Down scroll on the primary axis. Use Shift with those
keys to scroll horizontally in the two-axis area.

Use **View switcher** to author pages selected by the host. Add each page
as a child and use a layout as the child when a page needs several widgets.
In **Properties**, choose the initial page, a unique binding, and an instant
change or crossfade. Select a child in the outline to show it in Preview.
Use `select_page` in generated C++ or `plainroot_toolkit_lua_view_select_page_v1`
in a Lua host to select a page by binding and zero-based index.

Use **Disclosure** for a section the user can expand or collapse. Add the
section content as children. To keep a button available when the body is
collapsed, add it directly under the Disclosure and select it in **Header
action**. **Initially expanded** sets the default for the generated views.
Selecting a body widget in the outline opens it temporarily in Preview.

Use **Preview**, **Blueprint**, and **Code** at the end of the workspace
toolbar. At compact widths, choose the view from the **Workspace view**
dropdown with the keyboard or pointer. Preview shows the rendered layout. Blueprint shows the same layout
as a monochrome schematic. Text appears as wireframe lines, and widgets show
their width and height in pixels inside the outline when the label fits.
The spacing guides and selected-widget size are also measured in pixels,
independent of zoom. The hierarchy lets you expand and collapse containers,
select and inspect widgets, and reorder or remove widgets. The path above the
outline shows the selected widget's ancestors. Code shows the selectable C++
and Lua output with syntax highlighting from Plainroot's shared source library.
In Blueprint, **Show widget code** selects the generated range for the
current widget. In Code, place the caret inside a widget's code or select a
range, then use **Reveal widget in Blueprint**. Code expanded from a reusable
view leads back to that particular instance in the outline.

When there is room for both panes, Code opens beside the live Preview.
Selecting a widget in Preview highlights its generated code. Focus the divider
and use the arrow keys, or drag it to adjust the widths. Use **Preview beside
code** in the Code toolbar to give the source the full workspace. Code falls
back to a single pane as the window narrows and resumes the split when it fits.

Open **Problems** from the workspace toolbar to see failed validation,
missing preview dependencies, and the latest export issue. Use **Go to
problem** to return to the affected field or export action. The property draft
stays in Properties while you switch views.

In Preview and Blueprint, the toolbar shows the layout's logical dimensions.
Use the **Viewport size** icon to choose Phone,
Tablet, Laptop, or **Custom…**. Custom opens width and height fields that
collapse after you apply the size. Use **Rotate viewport** to swap the
dimensions. The **Zoom** menu offers 25% through 200% and **Fit to window**.
Scaling the preview preserves the selected logical dimensions and layout.
The preview scrolls when the page is larger than the available workspace.
For a responsive view with two branches, the indicator above the canvas shows
the active branch and its width threshold. Choose **Just below breakpoint**
or **At breakpoint** from **Viewport size** to switch between the two widths
while keeping the current viewport height. If the selected widget is in an
inactive branch, **Reveal hidden widget in outline** focuses its Blueprint row
so you can inspect or edit it.

In Blueprint, choose **Export PNG…** in the workspace toolbar to save the
active view as an image. In Preview or Blueprint, you can also choose
**File → Export Blueprint as PNG…**.
The PNG uses the current viewport dimensions at one image pixel per layout
pixel. It includes the schematic, widget dimensions, and spacing measurements.
The Designer panels, selection highlight, and editor zoom are excluded.

Designer records applied edits to unsaved designs and applications in private
recovery drafts under `$XDG_STATE_HOME/plainroot/designer/recovery`. If
`XDG_STATE_HOME` is unset, it uses `~/.local/state`. A launch without a file
offers drafts from interrupted sessions. You can also open **File → Recover
unsaved designs…** to restore or discard a draft. A restored design saves
back to its original file if that file still matches the saved baseline.
Use **Save As…** if the original moved or changed.

Use the **View settings** gear to control widget outlines in the side sheet.
The sheet overlays the end of the workspace, so the preview keeps its current
size and remains interactive where visible. Close it with the close button or
Escape while it has keyboard focus. **Widgets** opens the searchable,
categorized palette beside the canvas on wider windows and in place of the
canvas on compact windows.
Hover over a widget or focus it with the keyboard to read a short description.

Use **Edit → Duplicate widget** (Ctrl+D) to copy the selected widget and its
children immediately after it. Copied slots, page controls, progress
indicators, and pickers receive their own identifiers. **Edit → Wrap in
column** (Ctrl+Shift+G) puts the selected widget inside a new column at its
current position. Each operation takes one Undo step.

The [Designer roadmap](docs/roadmap.md) covers the IDE integration, additional
widgets, project import, and MCP edits.
The [component catalog](docs/component-catalog.md) records what the palette and
both exporters support.

## Build and run

Configure with `plainroot-toolkit` 0.22.21, `plainroot-ui` 0.37.2, and
`plainroot-image` 0.5.0 or later. The build also requires `plainroot-source`
0.1.2 or later, `plainroot-core`, `plainroot-i18n`, `glib-2.0`, and
`nlohmann_json` and Cairo through `pkg-config`. The optional
`plainroot-ui-mdviewer` package enables the native Markdown preview. The tests
also load exported Lua in a native host when `plainroot-toolkit-lua` 0.9.28 or
later is installed. Use `-Dlua_export_tests=enabled` to require the adapter.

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
**Copy code** copies the entire selected output. **Compare with file…**
shows which lines differ from the file on disk. Exporting to a differing
file opens that comparison with a **Replace file** action. If the file
changes during review, Designer shows the new differences and waits for you
to confirm again. For a comparison that exceeds the display limit, choose
a new export path to keep both versions.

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

## Application projects

Use **File → New application** or open [the routed example](tests/application.json).
Choose a page, partial, or dialog from **Application views** and edit its
layout on the usual canvas. **Application settings** adds views, sets the
startup page, edits About metadata, and records shortcut defaults in
application, window, or modal scope. Use `route.<view-id>` and
`dialog.<view-id>` as button action IDs for host navigation. A generated
consumer attaches callbacks for these IDs, About, and any other app commands.

In **Application settings**, set a page’s **Destination icon** for the navigation
drawer or rail. Use **Show as a tab in** to place a page alongside another
page in that destination. The destination page is the first tab and each tab
keeps its own localized title and route ID. Any page can be the startup page,
including a grouped tab. The C++ descriptor records icon and tab placement.
For Lua, load the startup route’s view resource to read Toolkit’s navigation
metadata.

Choose a binding under **Saved shortcuts** to see its scope, command, and key
combination. **Apply shortcut** adds or updates the default. Clear the shortcut
and apply to remove it. Designer names the command when a shortcut conflicts
with another default in the same scope.

Set the About dialog title, summary, and optional logo resource ID in
**Application settings**. Use **About credits** to add or edit a role and
name. The C++ descriptor and `host.lua` carry the title, standard dialog
labels, credit roles and names, and logo ID. Translate the labels and roles
through the generated gettext template. The host supplies the packaged
version and resolves the logo ID to RGBA pixels for Toolkit.

For a dialog view, set **Dialog presentation** in **Application settings**.
Choose **Side sheet** or **Bottom sheet** to present the generated form.
Choose **Confirmation dialog** on an empty dialog view and enter its message,
button labels, and command IDs. The view title supplies the dialog title.
**Preview confirmation** opens the authored dialog with inert commands. Apply
the settings to save them. The C++ view descriptor and `host.lua` carry the
presentation and confirmation fields. The host opens the named dialog and
dispatches the authored commands. Leave the Cancel command ID empty for a
button that only dismisses the dialog. **Host default** leaves presentation
to the application and is the default for older projects.

To rename a view, edit **Current view ID** and choose **Apply application
settings**. Designer updates the startup route, navigation destinations,
actions, shortcuts, and reusable instances that refer to the view. One Undo
restores the previous ID and references. Generated file names and factory
names follow the new ID. Use that ID in handwritten host code that names the
view directly.

To reuse a partial, select a widget in its outline, open **Application
settings**, and expose a property such as `label` under a parameter ID.
Switch to the destination, then insert the partial using its ID and an optional
parameter override. Select a placement in Blueprint and choose **Edit instance
overrides** to change its exposed parameters. Turn off an override to inherit
the shared value again. **Apply overrides** commits the changes together.
**Edit shared definition** opens the partial itself. Changes to application
settings and view contents share the project's Undo and Redo history.

To remove a view, select it under **Application views** and use **Application
settings → Review view removal…**. The review identifies the startup page,
navigation and action links, grouped tabs, shortcuts, and reusable instances
that depend on the selected view. Resolve those references before confirming removal. To
remove one placement, select the instance in the Blueprint outline and use
**Remove**. Both operations are undoable.

**File → Export application…** creates or refreshes a `generated` directory
under the chosen folder. Designer records the SHA-256 hash of each generated
file in `.plainroot-designer-export`. If a file was edited or removed, or an
extra entry was added, Designer lists the affected files and leaves the
directory intact. A folder created by an older export can be adopted when
its file set and contents match the current design.

```sh
plainroot-designer --export-application tests/application.json generated
plainroot-designer --export-application-file tests/application.json application.hpp application.hpp
plainroot-designer --regenerate-application tests/application.json generated
plainroot-designer --check-application-export tests/application.json generated
```

`--export-application` writes a fresh bundle. `--regenerate-application`
uses the same guarded replacement as the Designer window. It requires a
filesystem that supports atomic directory exchange for updates. The export
check compares the generated file names and contents without writing to the
directory. Pass `--without-messages` when the consumer keeps its gettext
template separately.

The bundle contains `application.hpp` with native factories and host
descriptors, `application.lua` and the declarative Lua view files, `host.lua`
with About and shortcut metadata, and a contextual gettext `messages.pot`.
The consumer builds its own runtime host and keeps its catalogs outside
`generated`. Merge an existing catalog against the refreshed template, then
review fuzzy entries before compiling it.

```sh
msgmerge --update --previous po/de.po generated/messages.pot
msgfmt --check --check-format -o /dev/null po/de.po
```

## Import a Lua view

Choose **File → Import Lua view…**, select the source project folder, then
choose an `.ui.lua` file inside it. The recovered design opens in Preview
with the import report beside it. Use the report arrows to inspect each
result and **View source** to jump to the captured source excerpt at its
original line and column. **Export import copy…** writes the current design
and the original recovery report to a new `imported-view` folder inside the
selected destination. **Export code with report…** writes the applied design,
original report, and both generated views to a new `imported-code` folder.
The generated views carry the same placeholders shown in Preview. Use
**File → Import report** to return to the report while the imported design is open.

The CLI takes the project directory, a project-relative view path, and a
fresh output directory. These commands run from a Plainroot Toolkit checkout.

```sh
plainroot-designer --import-lua examples/lua_todos task_editor.ui.lua imported-task-editor
plainroot-designer imported-task-editor/view.json
plainroot-designer --export-cpp imported-task-editor/view.json task-editor.hpp
plainroot-designer --export-lua imported-task-editor/view.json task-editor.ui.lua
```

Append `--with-code` to either import command to include `view.hpp` and
`view.ui.lua` beside the original recovery report in the new directory.

The importer reads a regular UTF-8 file up to 256 KiB beneath the selected
directory using Linux `openat2`. The literal subset accepts an API v1
`return { ... }` table with identifier keys, array entries, decimal numbers,
booleans, nil, quoted strings with simple escapes, and comments. It recovers
rows, columns, padding, labels, paragraphs, buttons, switches, text fields,
text areas, and slots. Executable expressions and nonliteral view files are
rejected without producing a copy.

Open `import-report.json` beside the independent design to see the source path,
fingerprint, and zero-based byte ranges keyed by the resulting node IDs.
A partial node retains its recovered properties and lists fields that need
review, such as translation contexts and host binding names. An opaque node
appears as a named placeholder. Designer keeps the source project intact.

## Import a C++ view

Use **File → Import C++ view…**, then select the project folder and a C++
source file or header. If the file contains multiple recoverable views, choose
a function by its name and source location, then select **Import view**. The
current design stays open while the chooser is pending. The imported view
and report use the source captured when the file was selected. On the command
line, pass a unique function name to select a view. This example runs from a
Plainroot Toolkit checkout.

```sh
plainroot-designer --import-cpp examples/canvas_demo main.cpp build_ui imported-canvas
```

The C++ importer reads a single file through the same scoped reader as Lua.
It recognizes direct native widget construction and child attachment,
Designer’s generated append helper, and simple `add_child` wrappers.
It recovers rows, columns, padding, vertical scrolling, adaptive grids,
labels, plain paragraphs, buttons, switches, text inputs, and generated
host slots. Its report links unsupported widgets, unresolved references,
and dynamic construction to the captured source. The syntax reader skips
headers, compilation databases, and project build scripts.

Meson enables this importer when pkg-config finds Tree-sitter 0.25 or newer
and the C++ grammar 0.23 or newer. Use `-Dcxx_view_import=enabled` to require
both at configure time.

## Review agent edits

Start Designer with a private local socket and open the design to share.
Configure your MCP client to run the stdio command with the same socket.

```sh
session=$(mktemp -d "${XDG_RUNTIME_DIR}/designer.XXXXXX")
plainroot-designer --agent-socket "$session/agent.sock" tests/settings.json &
```

```sh
plainroot-designer --mcp-stdio "$session/agent.sock"
```

- `designer_read` reads a page of up to eight widgets from the current view.
  It supplies the document ID, revision, widget IDs, and sibling positions.
- `designer_propose` stages up to 16 typed rename and move operations in one
  group. Use the document ID and base revision from the read. A move uses
  `parentId: 0` for the root and `beforeId: 0` to append after the last sibling.
- `designer_proposal_status` reads the recorded outcome by request ID.

Open **File → Review proposed edits…** to see the proposed layout and before
and after values. **Accept edits** applies the group in one undo step.
**Reject edits** leaves the document as it was. Normal Save persists accepted
changes. A document edit or view switch invalidates pending proposals from
the earlier revision or view. Reusing a request ID with identical content
returns its recorded outcome. The window remembers up to 128 proposals
until it closes.

For the acceptance fixture, open a copy of `tests/settings.json` and run
the [SDK probe](tests/mcp_sdk_probe.py) with MCP Python SDK 1.25.0. Follow its
prompts in Designer to reject, preview, accept, save, and undo the changes.

## License

GNU General Public License version 3 or later. See [LICENSE](LICENSE).
