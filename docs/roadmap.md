# Plainroot Designer roadmap

Build the Plainroot Designer first. It will author, preview, save, and generate
views for the Plainroot Toolkit. Plainroot IDE is the first application to use a
generated view on startup. Both apps remain independently
installable in the optional Dev Tools workspace.

The [Designer usability study and delivery roadmap](https://github.com/LineageWorks/plainroot-docs/blob/main/plainroot-designer-study.md)
defines the current phase order and acceptance gates for editing, component
coverage, application composition, and IDE integration.

## Pre-IDE acceptance record

The baseline uses Designer `f540d25` on the Dell Vostro 5590 reference laptop
with an i7-10510U and 16 GB of installed memory. The staged stack uses
`plainroot-ui` 0.34.14, `plainroot-toolkit` 0.22.15, and
`plainroot-toolkit-lua` 0.9.0. Five runs opened the five-widget settings form in
a private Wayland session at the laptop reference size. The first Toolkit
frame arrived after a median of 304 ms, with a 290–396 ms range. Median peak
RSS at that point was 187 MiB. Five separate workflow runs measured the
first empty-form insertion plus synchronous CPU layout at a median of 8.0 ms,
with a 7.8–9.5 ms range. That timing covers the measured edit and layout path.
Use a first-frame median of 400 ms, median RSS of 225 MiB, and insertion plus
layout median of 16 ms as initial regression targets for the same fixture and
host. The per-view limit remains 32 nodes.

The reference captures open the unedited five-widget settings fixture in
installed Designer `a15c9e7` using Desktop `c6e0c36` and the light theme.
Start the Designer with that fixture in each private Wayland display
profile, set **Viewport size** to the matching preset, and select
**Fit to window** under **Zoom**. [Settings fixture](../tests/settings.json)

- Phone portrait at 390×844. [Capture](images/settings-phone.png)
- Tablet portrait at 768×1024. [Capture](images/settings-tablet.png)
- Laptop landscape at 1366×768. [Capture](images/settings-laptop.png)

A first launch in the fresh laptop session reached the Toolkit frame at
330.2 ms and 230.6 MiB peak RSS. Five subsequent launches in that session
had medians of 264.1 ms and 200.9 MiB. The five-run medians were within
the original startup budgets.

| Gate | Evidence |
| --- | --- |
| Baseline | The legacy settings form remains in `tests/settings.json` and runs in both generated hosts. The component inventory and target dispositions are in the family study. |
| Editing | The Designer workflow test covers keyboard search, insertion, inspection, undo, focus navigation to Code and Export, and drag and drop. The installed keyboard replay passed the complete edit and export workflow at phone, tablet, and laptop sizes. |
| Nested layouts and properties | The document test covers v1 migration, stable IDs, child constraints, cycles, and transactional edits. The nested generated form exercises responsive geometry, synchronized numeric bindings, and required-field validation in C++ and Lua. |
| Routed application | The application fixture loads the generated manifest, verifies two routes and separate partial overrides, mounts a named native slot, rejects invalid references and shortcut conflicts, and keeps a dirty draft across navigation and resize. The localized fixture runs in English, German, Russian, Arabic, and Hebrew. Its window smoke test exercises About, the generated dialog, shortcut registration, and FileChooser cancellation. |

The routed fixture lives in [tests/application.json](../tests/application.json).

Application settings authors a bundled destination icon and can place a page
as a tab in another page's destination. Each tab keeps its localized title and
stable route ID. Rename updates tab-group references, and removal review names
the dependent tabs. The model tests cover older projects, invalid group and
icon references, standalone destinations, and routing to a tab at startup.
The C++ descriptor carries the icon and group ID. Lua uses Toolkit's navigation
metadata in the startup route's view resource.

With UI 0.37.2, Toolkit 0.24.0, and Toolkit Lua 0.10.0, the staged Designer
opened the grouped fixture and saved Settings as a standalone destination
with its own icon. English and Hebrew ran at 1366×768, German at 390×844,
and Russian and Arabic at 768×1024. Each run checked both controls, undid and
redid the edit, and produced identical saved bytes. C++ built against the
staged SDK and Lua loaded through its staged adapter. Both hosts mounted
the two authored tabs, followed their route actions, kept the dirty draft
through resize, and exercised About, the generated dialog, shortcut
registration, and chooser cancellation. All four translated catalogs match
the generated message template. [Application host test](../tests/application_host_test.cpp)

Application settings lists the saved defaults by scope, key combination, and
command. Invalid input focuses the shortcut field, and a collision names the
existing command. The workflow test also covers saving a key combination in a
different scope, clearing a default, and restoring it with Undo. With UI 0.37.2
and Toolkit 0.24.0, installed checks repeated those edits in English and Hebrew
at 1366×768, German at 390×844, and Russian and Arabic at 768×1024. All five
saved projects matched byte for byte. [Workflow test](../tests/design_workflow_test.cpp)

The staged C++ and Lua hosts each replayed F1, Ctrl+D in the window,
Ctrl+D in the dialog, and copy and paste in a focused text field. The modal
binding took precedence in the dialog. The window binding still ran after
Toolkit rejected a conflicting replacement. Copy and paste operated on the
draft while a matching window shortcut stayed idle. The two hosts passed in
all five locales with wtype 0.4 and the staged SDK above.

To repeat the keyboard check, build the application fixture with Lua enabled
and run it in a private compositor that supports the virtual keyboard
protocol. From the Desktop workspace, set `fixture_dir` to the Designer Meson
build, `design` to the fixture's `tests/application.json`, and `wtype_bin` to
the absolute path of wtype.

```sh
PLAINROOT_DEBUG_EXIT_SESSION_ON_APP_EXIT=1 \
  just --set locale en debug-session --existing-only --daemons none \
  --agent-project plainroot-designer --laptop -- env \
  PLAINROOT_DESIGNER_WINDOW_FIXTURE=1 PLAINROOT_DESIGNER_WTYPE="$wtype_bin" \
  "$fixture_dir/designer-application-test" "$design" "$fixture_dir/application.lua"
```

Application settings stores the About title, logo resource ID, and ordered
credits in the version 3 project format. Versions 1 and 2 still open. The
generated C++ descriptor and Lua host data supply the localized dialog
labels, summary, and credit roles. The host resolves the logo and supplies
its packaged version. With UI 0.37.2, Toolkit 0.24.0, and Toolkit Lua 0.10.0,
both staged hosts displayed the localized title, version, summary, credits,
and logo. Close and Escape restored focus to the draft field. Designer
saved identical About edits in English and Hebrew at 1366×768, German at
390×844, and Russian and Arabic at 768×1024. Regenerating the message template
twice produced identical bytes. Merging a changed About title flagged it for
review and retained the unchanged Workspace translation in all four PO
catalogs. [Application fixture](../tests/application_host_test.cpp)

Dialog views can now record a side sheet, bottom sheet, or confirmation in
the version 4 project format. Older designs keep their host-selected
presentation. Designer previews a confirmation with its authored title,
message, and button labels. The host receives the named confirm and optional
cancel commands in both exports. The workflow test rejects converting a
view that still contains widgets, identifies missing command targets, and
reports confirmation references when reviewing view removal.

With UI 0.37.2, Toolkit 0.24.0, and Toolkit Lua 0.10.0, the staged C++ and
Lua hosts opened the generated bottom-sheet form and confirmation dialog.
Each verified the localized labels, dispatched the confirm and cancel
commands, and returned to the same page. Designer previewed a draft label
and saved identical files in English and Hebrew at 1366×768, German at
390×844, and Russian and Arabic at 768×1024.
Both staged hosts also opened a side-sheet variant in English and Hebrew
at 1366×768.
[Application fixture](../tests/application_host_test.cpp) · [Authoring workflow](../tests/design_workflow_test.cpp)

Application settings renames the current page, dialog, or partial in one
Undo transaction. Model checks cover the startup page, drawer destinations,
button and rich text actions, shortcuts, and stable partial instance IDs.
Duplicate IDs and a shortcut collision leave the project unchanged. The
workflow test renames a non-startup page, keeps it selected through Undo and
Redo, then saves and reopens it as the new startup page.

With UI 0.37.2 and Toolkit 0.24.0, the staged app renamed the existing
startup page in English and Hebrew at 1366×768, German at 390×844, and
Russian and Arabic at 768×1024. Each run rejected a duplicate, undid and
redid the rename, and produced identical saved bytes. Managed regeneration
replaced the old view resource and passed the freshness check. The generated
C++ host built against the staged SDK, and both the C++ and Lua hosts opened
the renamed startup page and navigated back to it from Settings.

Blueprint edits the text, Boolean, and numeric overrides of an existing
instance and opens its shared definition through a separate action. Turning
off an override restores the definition's value when applied. The workflow
test covers validation and Problems navigation, Undo and Redo, reopening the
overrides by instance ID, and generating C++ and Lua after the edit. It
verifies that the second instance retains its own value.

In the staged app with UI 0.37.2 and Toolkit 0.24.0, English and Hebrew at
1366×768, German at 390×844, and Russian and Arabic at 768×1024 each applied
an instance edit, restored the shared value, and opened the definition.

**Review view removal** shows startup, route, dialog, shortcut, and instance
references before enabling removal. It also reports pages and dialogs that use
the definition through a nested partial. Remove a placement individually in
Blueprint to keep the shared view available. The workflow test checks both
reference paths, separate instance removal, and undo, redo, and saved removal
at 1366×768 in LTR and 390×844 in RTL.
[Workflow test](../tests/design_workflow_test.cpp)

The staged app with UI 0.37.2 and Toolkit 0.24.0 protected the startup page
and named a reusable instance in English and Hebrew at 1366×768, German at
390×844, and Russian and Arabic at 768×1024. In each locale, Enter confirmed
an unreferenced page's removal and Undo restored its view and contents.

## Keyboard editing acceptance

The installed Designer from `e3aa7be` ran in private Wayland sessions at
390×844 and 1366×768 in English and 768×1024 in Arabic. The staged SDK used
UI 0.34.16, Toolkit 0.22.15 at `419ab47`, Toolkit Lua 0.9.1, Render 0.16.4,
and Markdown viewer 0.1.1. Virtual keyboard input drove the app and an XDG
FileChooser fixture returned the selected paths. The focus trace observed
the accessibility tree during rendering.

Start Designer in the desired display profile with a writable copy of
[settings.json](../tests/settings.json). Press Ctrl+O and choose that copy.
Use Tab and Enter to open Widgets if needed. In English, search for
`lab`, then Tab to **Label** and press Enter. In Arabic, Tab to the
localized **Label** entry. Tab to the added outline row and press Enter.
The inspector focuses **Widget label**. Enter a new caption and apply
the properties. Press Escape to return focus to the edited outline row,
then Ctrl+Z to restore its original caption and Ctrl+S to save.

At phone width, close **Widgets** to return to the workspace. Tab to
**Preview** and use the next arrow to select **Code**. Press Shift+Tab to
reach **Export**, then press Enter and choose a destination for the C++
file. After the chooser closes, use Shift+Tab to reach **Code language**.
Select Lua with the next arrow, then use Tab to reach **Export** again.
The forward arrow is Right in English and Left in Arabic.
Close and reopen the saved design with Ctrl+W and Ctrl+O.

Each save retained the five original widget IDs and the new label with its
initial caption. Focus returned to the edited row when the sheet closed.
The GUI exports matched fresh CLI exports byte for byte. On all three
runs, the exported C++ header compiled into the paired host fixture and
the Lua export loaded through Toolkit Lua. The host fixture checked the
text, boolean and action callbacks and the native Markdown slot.
[Paired host fixture](../tests/generated_view_test.cpp)

The installed replay also passed at all three sizes with Designer `a15c9e7`
and Desktop `c6e0c36`. The SDK used UI 0.34.31, Toolkit 0.22.21, Toolkit Lua
0.9.28, Render 0.16.4, and Markdown viewer 0.1.1. The paired host fixture
compiled and ran with the exports from each replay. Shift+Tab from **Code**
reached **Export** directly with the Arabic tablet palette open.

**File → Open Settings example** opens an untitled, editable copy of the
Settings fixture. The workflow test checks the preview and compares both Code
outputs with the original fixture. Staged Wayland checks ran at 390×844 in
German, 768×1024 in Russian and Arabic, and 1366×768 in English and Hebrew.
Canceling the discard prompt kept the current edit. Confirming opened the
example, and Save requested a new path and saved identical bytes in all five
locales. The saved copy's C++ and Lua exports matched the original fixture's
exports byte for byte.
[Settings fixture](../tests/settings.json) · [Workflow test](../tests/design_workflow_test.cpp)

The current workspace has a searchable, categorized widget palette and
places the widget hierarchy and logical size readout in Blueprint. The Edit
menu and keyboard shortcuts support duplicating a widget subtree and wrapping a
widget in a column. The workflow test exercises both commands with saved
designs and application projects, including undo and reusable view placement.
The document test covers reference remapping and rejection of an invalid wrap.
[Workflow test](../tests/design_workflow_test.cpp) · [Document test](../tests/document_test.cpp)

The Blueprint outline uses the shared Tree widget. Expand or collapse a
container to narrow the outline, and use the breadcrumb above it to read
the selected widget's path. The workflow test covers keyboard expansion,
selection, focus return from Inspect, and dropping from the palette into the
outline. The shared UI layout test checks row selection and captured pointer
gestures after scrolling in both text directions.
[Workflow test](../tests/design_workflow_test.cpp) · [UI layout test](https://github.com/LineageWorks/plainroot-ui/blob/main/tests/layout_containers_test.cpp)

Blueprint draws a monochrome schematic with measurements in `px` from the
live layout. Its guides measure horizontal and vertical gaps between adjacent
widgets. The schematic represents text with lines and places width and height
inside each widget outline when the label fits. Selection and dragging use
the current layout and visible branches. **Export PNG…** in the Blueprint
toolbar and **File → Export Blueprint as PNG…** save the schematic at the
viewport dimensions. The workflow test checks the toolbar at all three
reference sizes, a text line and its widget dimensions, a 12 px vertical gap,
an edited 24 px horizontal gap, and the return to themed Preview. Installed
checks at all three reference window sizes canceled and completed the save
chooser in all five locales. At each size the 390×844 Settings PNG was
identical before and after applying Fit to window. Rotating the viewport
produced an 844×390 PNG.
[Workflow test](../tests/design_workflow_test.cpp)

Valid drop targets show an edge before or after a widget or a frame around a
container. **Edit → Move widget…** offers the validated destinations by
keyboard. The workflow test checks all three markers, rejection of an invalid
drop, cancellation, and stable selection through move and undo. Staged
Wayland runs with UI 0.37.2 and Toolkit 0.24.0 exercised keyboard reparenting,
Escape, and undo at 390×844 in English and German, 768×1024 in Russian and
Arabic, and 1366×768 in Hebrew.
[Workflow test](../tests/design_workflow_test.cpp)

Properties identifies the selected widget and holds unapplied values through
sheet dismissal, Code, and workspace reflow. Selection and application-view
changes with a draft offer **Keep editing** or **Discard**. An explicit Apply
commits all changed fields in one undo step. The workflow test checks reflow
at the three reference sizes, preservation of the saved file during a draft,
and valid and invalid option and table column edits while switching entries. Staged Wayland
checks with UI 0.37.2 and Toolkit 0.24.0 exercised the localized confirmation,
discard, undo, and the close confirmation at 390×844 in English and German,
768×1024 in Russian and Arabic, and 1366×768 in Hebrew. The Hebrew run also
exercised application-view switching with a draft.
[Workflow test](../tests/design_workflow_test.cpp)

Preview and Blueprint name the active responsive branch and its width
threshold. The **Viewport size** menu jumps to that threshold or one logical
pixel below it while keeping the viewport height. The outline reveal action
focuses a widget in an inactive branch for inspection or editing. The workflow
test covers nested branches, both sides of the width threshold, and focus at
the three reference sizes in both text directions. A staged Wayland check
exercised selection, reveal, and rotation at phone size in English and German,
at tablet size in Russian and Arabic, and at laptop size in Hebrew. A second
staged check switched between 599×844 (narrow) and 600×844 (wide) in all five
locales. [Nested layout fixture](../tests/nested.json)

Every palette entry offers a short description on keyboard focus or pointer
hover and exposes the same text to assistive technology. The workflow test
checks coverage at all three reference sizes in both text directions. The
staged Wayland check verified keyboard and pointer tooltips and Escape
dismissal in English and German at phone size, Russian and Arabic at tablet
size, and Hebrew at laptop size.

### Live theme changes

Installed Designer `337b7ad` used UI 0.37.2, Toolkit 0.24.0, Render 0.16.4,
and Settingsd 0.1.0. In a private Wayland and D-Bus session, the settings
client switched from light to dark, applied a high-contrast snapshot with a
20-unit base font, and restored the original light theme. Designer emitted
each updated theme. The Settings form's Appearance label grew from 16.3 to
23.3 logical units at 390×844 in German and from 18.6 to 23.3 at 768×1024
in Russian and Arabic and at 1366×768 in English and Hebrew.

To replay the edit, open a writable copy of the Settings fixture with the
private settings daemon enabled. Select **Appearance** in Blueprint and open
**Inspect selection**. Leave an edit in **Widget label** while the session's
color scheme and active theme change. The probe checked that focus stayed in
the field, the draft text survived, and Preview continued to show the last
applied value. After restoring light, **Apply properties** updated Preview and
**Save** wrote the same design in all five locales. C++ export reopened each
saved design and included the edited label.
[Settings fixture](../tests/settings.json)

### First-time participant trial

**Deferred.** Designer needs more development before a first-use study, and
no first-time participants are available yet. Current editing acceptance uses
the workflow tests and installed keyboard replay.

Revisit the study when Designer is ready and first-time participants are
available. Future Twitch or YouTube streams could help us meet people who
would like to volunteer.

## Recovery for unsaved designs

Designer writes a private recovery draft for applied edits in a design or
routed application. Recovery restores the design bytes, active application
view, and selected widget ID. The draft retains the last saved file bytes
for conflict detection. A durable Save or an explicit discard removes the
record. Recovery can take over an abandoned draft while other windows keep
working on their own drafts.

The recovery test exercises interrupted processes, concurrent ownership,
malformed records, private permissions, and preservation of an earlier
snapshot when a replacement is rejected.
[Recovery test](../tests/recovery_store_test.cpp)

A staged Wayland check restored and saved a design at 390×844 in German.
The Arabic check at 768×1024 restored an edited design after the original
had changed and verified that Save left the newer bytes intact. The Hebrew
check at 1366×768 restored the active view of a routed application and
verified that discarding a draft removed the recovery record.
The English laptop check recovered a new untitled design and cleared its draft
after closing it with **Discard**.

## IDE shell acceptance

IDE Gate A introduced the first consumer of a Designer-generated application.
The IDE starts from the C++ export and mounts six named regions with native
content. From Dev Tools, `just check-ide-design` compares the checked-in
exports with a fresh Designer export.

For the authoring check, Designer moved Project tasks above Workspace content
in a copy of the IDE project. The check caught the stale exports and accepted
the regenerated ones. The IDE rebuilt against Toolkit 0.22.15, UI 0.34.14,
and Toolkit Lua 0.9.0 with the same host code. The C++ and Lua tests laid out
both shells at phone, tablet, and laptop sizes, then compared keyboard focus
and action dispatch at laptop size in English, Arabic, and Hebrew. In a private
laptop-size Wayland session, the installed IDE opened a folder through the
Toolkit chooser with a portal fixture, expanded a nested directory, and opened
and saved a file by keyboard. The headless local workflow test also passed its
Git diff checks.

The native document slot fixture mounts the same Toolkit text area, Markdown
viewer, and Canvas2D drawing under the C++ and Lua workspace exports. It
switches tabs by keyboard across three viewport sizes, keeps the editor draft,
checks Canvas focus and drawing, and verifies that shell commands still work
after detaching and destroying the tabs. It attaches a fresh set after C++
view reconstruction and Lua reload. The paired run uses Render 0.16.2 and
Markdown viewer 0.1.0 alongside the Toolkit stack above.

The installed workbench with native document tabs passed the same workflow on
the original and Designer-reordered layouts in a private 1366×768 Wayland
session. Both builds used the same handwritten host sources and the staged
SDK with UI 0.34.16, Toolkit 0.22.15, Render 0.16.4, Markdown viewer 0.1.1,
and Toolkit Lua 0.9.0. The run opened the folder through Toolkit's FileChooser
with the portal fixture, expanded a nested directory, and edited a tracked
Markdown file. Keyboard selection loaded the unsaved buffer into Markdown.
Undo and Redo refreshed the preview. Canvas drew the document overview,
accepted line navigation by keyboard, and returned focus to the editor at
the selected line. The app detached Markdown and Canvas as their views
closed, saved both edits, displayed them in Git Diff, and opened a second
workspace. The C++ and Lua slot lifecycle fixture passed again on this SDK.

To repeat the installed check, start the IDE in the laptop debug profile.
Open a Git workspace with a tracked Markdown file of at least three lines
in a nested folder. Open that file and type an edit. Use Shift+Tab from the
editor to reach the tab strip and Right to select Markdown. Verify the
unsaved edit with Undo and Redo. Use Right, Tab, Down, and Enter to choose
another line through Canvas. Type on that line, save, and inspect both edits
in Git Diff. Open a second workspace and check that it starts without an open
document. Reorder Project tasks above Workspace content in a Designer copy,
regenerate both exports, and repeat using the rebuilt installed IDE.

The native Tabs API is in UI `334c143`. The workbench tabs are in IDE
`a84b58a`, followed by the automated freshness check in IDE `f0987db`.
With `-Ddesigner_export_check=enabled`, the IDE's Meson tests require an
installed Designer. The check passed for both fresh exports and rejected
the original C++ header and Lua view paired with the reordered project.
Desktop `a5634b2` pins UI 0.34.16, including the native Tabs API.
These early acceptance commits stayed on integration branches while IDE
development continued on `main`.

The `designer-gate-4-current` branch reapplies the tabs and freshness check
on top of IDE `3ee903c`, which adds document language overrides and local
source tools. The staged build used Plainroot Source 0.1.2 and Toolkit Lua
0.9.1. All 15 IDE tests passed, including the export check and source-tool
tests. The installed workbench passed the full laptop workflow again, from
the folder picker through Git Diff and workspace replacement.

Toolkit `419ab47` fixed the FileChooser request path and GVariant ownership
issues found by that run. The FileChooser lifecycle test and the installed
IDE workflow passed with GLib criticals set to fail the process.

The `designer-gate-4-owner-review` branch brings the tabs and export check
forward to IDE `baf24fa`, which adds live owner proposal review. Commits
`5e1ba93` and `6ad94d1` passed all 19 IDE tests, including the local debugger
and owner proposal fixtures. The stage used UI 0.34.17, Toolkit Lua 0.9.4,
Render 0.16.4, Markdown viewer 0.1.1, and Plainroot Source 0.1.2.

The installed laptop workflow passed on the original shell and the shell
with Project tasks moved above Workspace content. Both runs opened a
folder through the Toolkit chooser, edited a nested Markdown file, used
the Markdown and Canvas tabs, saved, inspected Git Diff, and replaced the
workspace. The C++ and Lua shell tests passed on both layouts. The
freshness check rejected the original C++ header and Lua view paired
with the reordered project and accepted the regenerated files.

The `designer-gate-4-latest` candidate brings the tab lifecycle and export
check to IDE `f8b55b3`, the current Dev Tools IDE pin at verification.
Commits `fea46f6` and `c8cdb47` passed all 30 tests with `connections` and
`designer_export_check` enabled. The staged SDK used Designer `0026ea0`,
UI 0.34.18, Toolkit Lua 0.9.9, Render 0.16.4, Markdown viewer 0.1.1,
Plainroot Source 0.1.2, and Plainroot Net 0.1.0.

Run `meson test -C build --print-errorlogs` with that SDK and a temporary
directory outside a Git checkout. The suite includes `local project workflow`,
`Designer workbench export freshness`, and `Designer shell focus and action
parity`. To repeat the layout change, move Project tasks above Workspace
content in Designer and rerun the freshness check before regenerating. It
must flag both `application.hpp` and `view_workspace.ui.lua`. Regenerate
both from the saved project, then rerun freshness and shell parity.

Both staged laptop runs opened a folder through the Toolkit chooser, expanded
a nested directory, edited a Markdown file, and switched to the Markdown tab
with unsaved text. Undo and redo refreshed the preview. The trace recorded
the native Markdown subtree detaching before Canvas rendered. Enter on a
Canvas line returned focus to the editor at that line. Saving produced the
expected two-line Git diff, and the chooser opened a second workspace. The
regenerated layout passed the same sequence with the same handwritten host.

Dev Tools `64a8366` adopted IDE `8a422fd` on `main` to close Gate 4. The
IDE advanced by one fast-forward commit from `4f077b3`, retaining the
Codex pane and project creation by folder path. The branch
`designer-gate-4-verified` retains the isolated verification pin.

On Desktop `c6e0c36`, the staged SDK used Designer `a15c9e7`, UI 0.34.31,
Toolkit 0.22.21, Toolkit Lua 0.9.28, Render 0.16.4, Markdown viewer 0.1.1,
Plainroot Source 0.1.2, and Plainroot Net 0.1.0. All 30 IDE Meson tests
passed with `-Dconnections=enabled -Ddesigner_export_check=enabled`.
The Designer `designer native document slot lifecycle` and
`designer generated application composition` tests passed with both
targets on the same SDK.

A fresh Meson build from IDE `main` passed all 30 tests after adoption.
The installed laptop run opened a nested Markdown file, kept the unsaved
edits through Undo and Redo in Markdown, and returned from Canvas to the
selected line. It saved both edits, showed them in Git Diff, and opened a
second workspace. The freshness test from `main` rejected the stale C++
and Lua exports of the reordered design and accepted the regenerated files.

Open a writable copy of `design/workbench.json` in the installed Designer.
Select **Project tasks** in the outline, activate **Move up**, and save.
The IDE freshness test reported both stale exports. After regenerating
with `plainroot-designer --export-application`, the freshness and C++ and
Lua shell parity tests passed. The changes were limited to the order of
the two slots in the project and its generated C++ header and Lua view.
Both staged IDE builds passed the installed laptop workflow described
above with GLib criticals fatal.

The installed IDE also opened the nested Markdown fixture in German,
Russian, Arabic, and Hebrew. Its accessibility tree exposed the localized
**Document views** and Markdown and Canvas names. The keyboard run
switched tabs, selected the second line through Canvas, and verified that
typing and saving changed that line in the file. Use Left to advance
through the tabs in Arabic and Hebrew.

## Generated-view startup profile

The reference Dell Vostro 5590 ran five measured launches per variant
after one warm-up each. The launch order rotated in a single private
Wayland session at 1366×768, scale 1, with the default light theme.
Desktop `c6e0c36` supplied UI 0.34.31, Toolkit 0.22.21, Toolkit Lua 0.9.28,
Render 0.16.4, and Vulkan renderer 0.5.1 for every launch. The nested form
used Designer `a15c9e7` exports. Both installed IDE builds used
`8a422fd`, Markdown viewer 0.1.1, Source 0.1.2, and Net 0.1.0.

The nested form opens the same 25-node responsive fixture in each host.
The Lua host expands its mounted root to fill its parent, matching the
space given to the native roots. The IDE opens the empty workbench, and
the comparison build replaces only the generated shell construction
with direct calls that mount the same six controls in the same order.
Timing starts immediately before process launch and stops at Toolkit's
first-frame callback. Peak RSS is the process high-water mark at that
callback. The low and high ends of the five measured runs are in parentheses.
This workload covers startup through the first frame.

The captures matched pixel for pixel below the compositor notification for
both native pairs. The Lua form had the same controls and filled the same
viewport, with small differences in text metrics and row positions.

| Variant | First frame, ms | Peak RSS, MiB |
| --- | ---: | ---: |
| Nested form, handwritten | 189.0 (186.1–195.9) | 194.7 (194.0–195.0) |
| Nested form, C++ export | 190.5 (188.4–195.3) | 194.3 (194.2–195.0) |
| Nested form, Lua export | 191.6 (188.5–196.9) | 195.6 (195.1–195.9) |
| IDE shell, handwritten | 184.2 (178.4–188.8) | 194.7 (193.6–195.1) |
| IDE shell, C++ export | 180.9 (180.0–189.6) | 194.3 (194.0–194.7) |

Put the pinned SDK's executables, pkg-config metadata, and libraries on
`PATH`, `PKG_CONFIG_PATH`, and `LD_LIBRARY_PATH`. From the Designer
repository, build the measurement probe and nested form host.

```sh
profile_dir="$PWD/tests/startup-profile"
profile_out=$(mktemp -d)
plainroot-designer --export-cpp tests/nested.json "$profile_out/nested_view.hpp"
plainroot-designer --export-lua tests/nested.json "$profile_out/nested_view.ui.lua"
c++ -std=c++23 -O0 -shared -fPIC $(pkg-config --cflags plainroot-toolkit) \
    "$profile_dir/first_frame.cpp" -o "$profile_out/first_frame.so" -ldl
c++ -std=c++23 -O0 -I src -I "$profile_out" \
    $(pkg-config --cflags plainroot-toolkit plainroot-ui plainroot-toolkit-lua) \
    "$profile_dir/nested_form.cpp" -o "$profile_out/nested-form" \
    $(pkg-config --libs plainroot-toolkit plainroot-ui plainroot-toolkit-lua)
```

Stage the IDE at `8a422fd` with `-Dconnections=enabled` and
`-Ddesigner_export_check=enabled`. In a separate worktree at that same commit,
apply `tests/startup-profile/ide-handwritten.patch` from Designer and stage it
with the same options. From the desktop workspace, pass the two installed
executables as `generated_ide` and `handwritten_ide` to the profile below.
Set `LD_LIBRARY_PATH` to the staged libraries inside the debug session so
its workspace defaults do not select a different SDK.

```sh
PLAINROOT_DEBUG_SKIP_WALLPAPERD=1 PLAINROOT_DEBUG_EXIT_SESSION_ON_APP_EXIT=1 \
    ./scripts/debug-session.sh --laptop -- env LD_LIBRARY_PATH="$LD_LIBRARY_PATH" \
    python3 "$profile_dir/run.py" "$profile_out/first_frame.so" \
    "$profile_out/nested-form" "$profile_out/nested_view.ui.lua" \
    "$generated_ide" "$handwritten_ide"
```

## Edit-to-preview profile

Designer `99b04cb` ran the installed five-widget settings form on the MSI
MS-7B98 development machine with an Intel Core i7-9700, AMD Navi 14 GPU,
and 47 GiB of usable memory. The staged SDK used UI 0.37.2, Toolkit 0.24.0,
Render 0.16.4, and the Vulkan renderer 0.5.1. Each reference size ran in its
own private Wayland session at scale 1 with the default theme. Five fresh
Designer processes were measured after one warm-up per size.

The probe opens Properties for **Appearance** and prepares **Appearance
options** as the draft. Timing starts immediately before **Apply properties**.
The first endpoint is UI command emission with the edited label visible in
Preview. The second endpoint is Vulkan accepting the presentation request
for that frame. The hidden sessions did not consistently return compositor
display feedback. Peak RSS covers startup through the edited frame.

| Logical window | Apply to commands, ms | Apply to Vulkan acceptance, ms | Peak RSS, MiB |
| --- | ---: | ---: | ---: |
| 390×844 | 11.09 (11.01–11.24) | 15.95 (15.83–16.31) | 83.9 (83.8–84.3) |
| 768×1024 | 11.31 (11.14–11.37) | 16.15 (15.93–16.29) | 83.9 (83.6–84.2) |
| 1366×768 | 12.10 (11.97–12.50) | 17.74 (17.59–18.45) | 83.8 (83.8–84.1) |

Values are medians with ranges in parentheses. Measure display latency and
set regression targets for these endpoints on the minimum-spec laptop.
[Edit probe](../tests/startup-profile/edit_preview.cpp)

The probe can also wait for the compositor presentation timestamp of the
edited frame. On the development desktop, a private headless Labwc 0.20.3
session at 1200×720 and scale 1 returned feedback in five measured launches
after one warm-up. The median was 18.07 ms, with a 17.90–18.37 ms range. This
run verifies the probe on a virtual output. The Dell Vostro 5590 still needs
a run on its display before setting the reference budgets.

The runner was verified with installed Designer `337b7ad` at all three
reference sizes in private nested sessions. Its display mode validated all
five measured samples at 1200×720 on the headless Labwc output and reported a
17.92 ms median edit-to-display latency, with a 17.87–18.27 ms range.

The probe checks for the changed label in both the emitted UI commands and
the Vulkan submission. Display mode then waits for feedback matching that
submission's committed Wayland frame sequence. A repeat run on the same
virtual output measured 18.12 ms median latency, with a 17.71–18.60 ms range.
An additional replay injected a discarded event with another sequence before
each real presentation. All six launches still used the edited frame's
timestamp.

Put the staged `plainroot-designer` on `PATH` and the staged SDK on
`PKG_CONFIG_PATH` and `LD_LIBRARY_PATH`. For an SDK staged with `DESTDIR`,
set `PKG_CONFIG_SYSROOT_DIR` to that staging root. Build the probe from this
repository, then run once per display profile from the Desktop workspace. The
runner checks the actual size and scale and collects five fresh processes after one
warm-up. It prints the hardware model and reports medians and ranges for edit
latency in milliseconds and peak RSS in MiB. It stores any recovery drafts
from the benchmark edit in a temporary state directory.

```sh
designer=$(command -v plainroot-designer)
design="$PWD/tests/settings.json"
runner="$PWD/tests/startup-profile/run_edits.py"
probe="$(mktemp -d)/edit_preview.so"
c++ -std=c++23 -shared -fPIC \
    $(pkg-config --cflags plainroot-toolkit plainroot-gfx-vulkan plainroot-render) \
    tests/startup-profile/edit_preview.cpp -o "$probe" -ldl
```

```sh
PLAINROOT_DEBUG_EXIT_SESSION_ON_APP_EXIT=1 just --set locale en debug-session \
    --existing-only --daemons none --agent-project plainroot-designer --laptop -- \
    env LD_LIBRARY_PATH="$LD_LIBRARY_PATH" \
    python3 "$runner" "$designer" "$probe" "$design" --size 1366 768
```

Repeat with `--phone` and `--size 390 844`, then `--tablet` and
`--size 768 1024` for the nested checks.

For the display baseline, run directly in the reference laptop's Wayland
session on its physical output at scale 1. Configure its compositor to allow
`org.plainroot.designer` to open as a floating window at the requested size.
The probe passes the requested size to Toolkit when creating the window. The
runner still verifies the size and scale reported by the compositor.
Set `compositor` to the name and version of the running compositor and
the physical output name and mode before running the loop.

```sh
(
    for size in '390 844' '768 1024' '1366 768'; do
        read -r width height <<< "$size"
        python3 "$runner" "$designer" "$probe" "$design" \
            --size "$width" "$height" --display --compositor "$compositor" || exit
    done
)
```

Display mode compares the presentation timestamp with the edit start on the
same clock. It accepts `CLOCK_MONOTONIC` and `CLOCK_MONOTONIC_RAW` and checks
that the reported time falls between the edit and receipt of the feedback.
The runner stops if feedback is unavailable, discarded, or missing. For valid
feedback, `edit_presentation_mode` records the compositor's refresh period in
nanoseconds (zero when unavailable) and its presentation flags in hexadecimal.
`edit_feedback_received` records the time from Apply to receiving the feedback
in milliseconds. The display latency comes from the compositor's timestamp.
Keep the resulting log with the baseline. It records the Designer executable,
probe, and fixture by SHA-256 and prints the SDK package versions reported by
`pkg-config`. Point `PKG_CONFIG_PATH` at the same staged SDK as the runtime.
[Edit runner](../tests/startup-profile/run_edits.py)

The direct launch validated feedback records at all three reference sizes on
a headless Weston 15.0.1 output using the raw monotonic clock. Both the
reported presentation and arrival of feedback took about 3.33 seconds there.
Headless Labwc 0.20.3 reported a 14.64 ms median at 390×640 using the monotonic
clock, with feedback arriving around 17 ms after Apply. The probe focused and
scrolled to the clipped **Apply properties** button before timing that edit.
A separate injection of a future presentation timestamp stopped the sample.

## Component catalog acceptance

Gate 5 passed on the staged SDK with UI 0.34.31, Toolkit 0.22.21, and
Toolkit Lua 0.9.28. The catalog records the supported properties,
dependencies, and host-owned operations. The app bar and menus batch
finished with matching installed C++ and Lua fixtures and keyboard
authoring at the three reference sizes. A separate build omitted the
Markdown viewer and passed the preview and unsupported-export diagnostics.
[Component catalog and reproduction steps](component-catalog.md)

A clean build of Designer `337b7ad` against the staged SDK used UI 0.37.2,
Toolkit 0.24.0, Toolkit Lua 0.10.0, and Markdown viewer 0.2.0. All 43 Meson
tests passed with `-Dlua_export_tests=enabled -Dcxx_view_import=enabled`,
using Tree-sitter 0.26.3 and the C++ grammar 0.23.4. The suite loaded the
generated Lua form and application, exercised the C++ and Lua document slot
lifecycles, and tested both static importers. The freshly installed binary
also verified that IDE `ac92be6` had current generated shell files.

## 1. Ship one editable native form

Build a Designer window with a component palette, document outline, property
inspector, native preview, and read-only generated source tabs. Start with a
settings form containing a column, label, bound text field, switch, and named
Apply action. Implement insert, select, reorder, property editing, undo, redo,
save, and reopen. Use real Toolkit widgets for layout preview at selected
viewport sizes and orientations. Select and reorder widgets in the preview and
outline, and drag palette widgets to insert them. Exercise application actions
and keyboard focus in the generated C++ and Lua hosts.

Keep the versioned, data-only design schema in Designer. Store each design with
its consumer. Use deterministic JSON as the first format candidate. Give every
node a persistent ID. Record ordered children, typed properties, message IDs,
English defaults, named actions, typed bindings, and slot contracts. Separate
sample data from application defaults. Validate schema versions, resource
limits, duplicate IDs, unsupported values, incompatible bindings, and broken
references before replacing the preview. Save atomically and retain the original
when upgrading a document. Keep undo history in the application.

**Acceptance.** Author the form from an empty document using the keyboard. Edit
and undo a label, save, reopen, and verify the order, IDs, values, focus behavior,
and preview. A rejected edit keeps the last valid preview visible and identifies
the affected node and property.

## 2. Qualify two code generators and live preview

Generate both targets from the same validated design. Emit C++ source and a
header using the installed public Toolkit and UI APIs. Emit declarative Lua for
the optional `plainroot-toolkit-lua` adapter. For each target, publish the named
actions, bindings, and extension slots the host must provide. Handwritten host
files own commands, models, service access, window lifecycle, and translations.
Build the generated C++ through Meson and load the Lua through the installed
adapter in a small test host. [Toolkit Lua application roadmap](https://github.com/LineageWorks/plainroot-docs/blob/main/plainroot-toolkit-lua-apps-roadmap.md)

Show full, selectable C++ and Lua output in the source tabs. Map generated
ranges back to design node IDs so users can select a widget and jump to its
source. Refresh the code and diagnostics after each valid edit. Save the
generated output to files through a separate Export action.

**Show widget code** selects the generated range for the Blueprint selection.
**Reveal widget in Blueprint** resolves the caret or selection to the smallest
mapped range and focuses its outline row. Expanded reusable view code links to
the particular instance. The document test covers deterministic maps, nested
menus, and repeat templates. The workflow test covers both source targets in
LTR and RTL and checks reuse of the same partial at two distinct instance IDs.
A staged Wayland check used both navigation directions in English and German
at phone size, Russian and Arabic at tablet size, and Hebrew at laptop size.
Staged exports matched the previous nested, repeat, and menu fixture outputs
and the routed application bundle byte for byte. The IDE's checked-in shell
also matched a fresh export under its workspace export check.
[Document test](../tests/document_test.cpp) · [Workflow test](../tests/design_workflow_test.cpp)

Code uses `plainroot-source` 0.1.2 for C++ and Lua syntax highlighting. The
read-only code block keeps the original UTF-8 bytes for selection and keeps
large sources readable as plain text when the highlighting limit is reached.
The workflow test verifies emitted colors, byte-exact selection, and Blueprint
navigation in both directions of text. Staged Wayland checks with UI 0.37.2
and Toolkit 0.24.0 confirmed colors and selection and clipboard parity with
both generated files in English and German at 390×844, Russian and Arabic
at 768×1024, and Hebrew at 1366×768.
[Workflow test](../tests/design_workflow_test.cpp)

Code can copy the complete selected C++ or Lua output and compare it with a
file without writing to it. An export to a differing file shows the old and
generated lines before enabling replacement. Designer compares the reviewed
bytes again before publication and keeps a file that changes during review.
Comparisons beyond the display limit can still be exported to a new path.
The source export tests cover context, line endings, stale review, permission
preservation, symlink rejection, and an edit injected during the atomic
exchange. Staged Wayland runs with UI 0.37.2 and Toolkit 0.24.0 used chooser and
clipboard fixtures to verify copied and exported bytes, a read-only
comparison, and a second review after a late edit. C++ was exercised in
English at 390×844, Russian at 768×1024, and Hebrew at 1366×768. Lua was
exercised in German at 390×844 and Arabic at 768×1024.
[Source export test](../tests/source_export_test.cpp)

| Feature | C++ target | Lua target | Qualification |
| --- | --- | --- | --- |
| Form controls, layout, localized text | Native widget constructors | Supported declarative nodes | Compare roles, order, keyboard traversal, values, and actions |
| Host-owned actions and state | Named dispatch and typed host bindings | Registered actions and adapter bindings | Replay identical input and compare host events |
| Responsive layout | Implement documented size rules using public APIs | Supported responsive views and layouts | Exercise each breakpoint and verify focus after switching |
| Native extensions | Publish named attachment points | Declare slots and resolve them through the adapter | Mount, detach, reload, and reattach each fixture |
| Components, repeat, tables, advanced controls | Qualify individually | Qualify individually against the installed adapter | Enable each authoring feature only after a passing target fixture |

Record support per property and target, including the required adapter version
and host integration. Normal export rejects unsupported widget types and
properties and identifies the widget ID, offending field or type, and containing
view when available. Opening the same file in Designer reports the problem
and keeps the open design visible. The workflow and export tests verify both
paths and check the original files and existing exports byte for byte.
Staged Wayland runs exposed the localized widget and view diagnostic in all
five locales across the three reference sizes.
[Export diagnostics test](../tests/export_diagnostics_test.py) · [Workflow test](../tests/design_workflow_test.cpp)

**Problems** opens from the workspace toolbar in Preview, Blueprint, and
Code. Draft validation links to the invalid inspector field, preview dependency
issues identify the missing package and widget, and export issues link to the
export action or comparison under review. Returning to a property keeps its
draft and puts focus back in the affected field. Escape returns focus to the
Problems button. The workflow test covers both reading directions at the three
reference sizes with light, dark, and high-contrast themes. Staged UI 0.37.2 and
Toolkit 0.24.0 runs exercised draft repair and retrying a rejected code export in
all five locales. A build without the Markdown viewer reported its package and
focused Sample Markdown in Arabic at 390×844 and Hebrew at 1366×768.
[Workflow test](../tests/design_workflow_test.cpp)

**Export code with report…** and the CLI's `--with-code`
option export imported views with supported placeholders and the original
machine-readable loss report. Write outputs to a dedicated generated directory.
Compare output hashes with the last export before replacing files, and show
externally edited outputs for review. Add a noninteractive export check so CI can
compare generated files with the committed design. Consumers build the committed
output with their selected Toolkit packages.

Application export records a SHA-256 history in the generated folder. The
window and `--regenerate-application` review mismatches before replacing an
export. An identical legacy folder can adopt history. A clean regeneration
publishes all generated files in one directory exchange. The test verifies
deterministic output, file additions and removals, preservation of externally
edited output, and rollback when a file changes during publication.
`--check-application-export` performs a read-only comparison and also runs
through the Dev Tools IDE check.
[Export test](../tests/application_export_test.py)

Staged Designer with UI 0.37.2 and Toolkit 0.24.0 exported a project through a
folder chooser fixture, recognized an unchanged export, and named an
externally edited file while preserving its bytes. Escape dismissed the
review at 390×844 in English and German, 768×1024 in Russian and Arabic, and
1366×768 in Hebrew.

Render validated changes using normal native widgets in a controlled sample host.
Coalesce preview updates and retain the last valid result. Preview and project
import run only Designer-owned parsers and sample components. Scope source
reads to the selected project and keep preview actions in the sample host.
Compiling and running generated C++ belongs to the trusted fixture or consumer
build. Review Designer and preview layouts at 390×844, 768×1024, and 1366×768
logical units, in that order. Use a single reachable work area at narrow widths
and side-by-side preview and code when space permits. Base reflow on available
space, preserve focus on resize, and use shared Material 3 theme tokens.
[Material 3 components](https://m3.material.io/components) ·
[Adaptive window guidance](https://developer.android.com/develop/ui/compose/layouts/adaptive/use-window-size-classes)

Code uses the native split pane with Preview at the logical start when the
workspace can give each pane 400 logical units plus a 12-unit divider. The
**Preview beside code** toggle restores the full-width source view. Narrowing
the window keeps the Code selection, scroll offsets, divider ratio, and open
Properties draft. Selecting a widget in the split Preview selects its source
range. The workflow test covers 1151 and 1152 logical units with Widgets open,
RTL ordering, keyboard focus, and a high-contrast theme with larger text.

Staged checks with UI 0.37.2 and Toolkit 0.24.0 showed one Code pane in English
and German at 390×844 and in Russian and Arabic at 768×1024. Arabic and Hebrew
at 1366×768 showed two 507-unit panes, and the keyboard toggle preserved the
same generated source widget. With Widgets open, the English run measured one
811-unit Code pane at 1151×768 and two 400-unit panes at 1152×768.
[Workflow test](../tests/design_workflow_test.cpp)

**Acceptance.** Both generated versions run the same settings form. Replay the
same keyboard and Apply actions against the sample state and compare the layout
branches, widget roles, focus order, and host events. Verify that regenerating
from the same input gives identical files and that the displayed code matches
the exported bytes.

## Independent widgets

Give the component palette a small catalog of built-in descriptors for add-on
widgets. A descriptor declares its package, typed properties, accessible name,
preview adapter, and host attachment contract. Keep each widget's parsing,
drawing, and lifecycle in the owning component. Use an explicit placeholder
with a diagnostic if a dependency or preview adapter is unavailable. Qualify
these first four attachment cases before designing a public extension API.

| Component | Live preview | Generated host attachment |
| --- | --- | --- |
| Workspace tree | Small in-memory hierarchy with a lazy-load fixture | Native Tree widget and host-owned workspace enumeration |
| Editor pane | Sample text and a focusable preview | IDE-owned editor widget and document lifecycle |
| Markdown viewer | Short UTF-8 Markdown fixture rendered through `plainroot-ui-mdviewer` | Native widget with host-provided Markdown and link handling |
| Canvas | Small Canvas2D fixture drawn with the Toolkit custom-render path | Host-provided native widget and named draw behavior |

C++ exposes named attachment points. Lua declares `slot` nodes and the host
resolves them through `plainroot_toolkit_lua_view_get_slot_v1`. Put long-lived
native slots outside responsive branches when possible. Lua requires unique slot
IDs across a view and excludes them from repeat templates. Release owning
extension handles before the old view is replaced or destroyed and reacquire
borrowed slots after reload. Exercise attach, detach, responsive changes, and
reload in both hosts. [Canvas2D roadmap](https://github.com/LineageWorks/plainroot-docs/blob/main/plainroot-cpp-canvas-roadmap.md) ·
[Markdown viewer API](https://github.com/LineageWorks/plainroot-ui-mdviewer#readme)

The palette offers Workspace tree, Editor pane, and Canvas as named slots
with built-in previews. The inspector can change a slot's preview and set the
Editor pane's sample text. The workflow test expands the mock Tree, focuses
the Editor, verifies Canvas draw commands and its accessible description,
and checks that both exports match the same slots with the preview properties
cleared. The paired lifecycle fixture mounts the four host widgets, exercises
them across viewport sizes, then detaches and mounts them again after reload.
[Authoring workflow](../tests/design_workflow_test.cpp) · [Host lifecycle fixture](../tests/slot_lifecycle_test.cpp)

Staged Wayland runs used UI 0.37.2, Toolkit 0.24.0, Render 0.16.4, and
Markdown viewer 0.2.0. Tree expansion by keyboard, editor focus, Canvas
rendering, and Markdown preview passed at 390×844 in English and German,
768×1024 in Russian and Arabic, and 1366×768 in Hebrew. A separate English
laptop build omitted the Markdown viewer and displayed the package name
while exercising the other three previews.

## 3. Make the IDE shell the first external acceptance test

Once nested layouts and the routed application fixture pass in both targets,
use Designer to author the IDE shell. Commit the editable design and generated
C++ view in `plainroot-ide`. Use that C++ view on the normal startup path and
run the Lua version in a test host with the same action and slot contract.
Regenerate the shell layout from the IDE design.

Design a project-open action, project tree pane, document region, and status
line. Mount the independent widgets through named slots. The IDE owns actual
filesystem enumeration, open documents, routing, dirty state, and Canvas data.
Populate directories on expansion and mount document-specific widgets on demand.

**Acceptance.** Start the installed IDE, open a project using the Toolkit
chooser, expand a nested folder, and open, edit, and save a text file using the
keyboard. Inspect its Git diff. Open Markdown and Canvas sample tabs, switch
between them, and verify focus and teardown. Change a pane label and layout in
Designer, regenerate, and rebuild. Check that the same handwritten host commands
still operate in the generated shell. Repeat shell smoke tests in the Lua fixture.

## 4. Add bounded project import

First reopen Designer-owned projects using their design document, schema version,
and generated-file hashes. Then let users select a Plainroot project directory
and choose a view from the recognized sources. Import the literal table subset
of declarative Lua with a static, bounded reader. Qualify it on a real Toolkit
Lua example. For C++, recover a documented subset of native widget
construction and attachment patterns. Start with generated fixtures, then
demonstrate a handwritten Plainroot view. Evaluate Clang tooling for the
handwritten path if source-level recovery needs AST resolution. Use an existing
compilation database only after validating paths and arguments. [Clang LibTooling](https://clang.llvm.org/docs/LibTooling.html)

Import into a new design document and preserve the selected project's source
files. Track the source path, range, and fingerprint per recovered node. Report
complete, partial, and opaque results. Give unresolved loops, helper functions,
external references, callbacks, and custom widgets visible placeholders with
links back to source. Test missing dependencies, malformed input, and dynamic
branches. Treat arbitrary C++ or Lua round-trip editing as a later design decision.

**Acceptance.** Import a chosen view from a real Plainroot project, inspect the
recovery report, open the result in live preview, and jump from an unresolved
element to its source. Export a new copy and verify the original project files
are byte-for-byte intact.

The CLI's literal Lua subset imports the Toolkit To Do editor
`examples/lua_todos/task_editor.ui.lua` at Toolkit `0b1b4b4`.
Its report contains four complete nodes, five partial nodes, and three opaque
placeholders for the two form fields and the dropdown. The installed Designer
opened this copy at 1366×768 in a private Wayland session, and its CLI exported
both targets. SHA-256 verification confirmed all files in the source project
were unchanged. The source range on each opaque entry locates its constructor
table. The CLI test exercises repeated imports, both exporters, scoped reads,
and malformed or executable input.

The installed Designer's **File → Import Lua view…** opened the same To Do
view through Toolkit’s folder and file choosers with a portal fixture.
The workflow ran in Wayland at 1366×768 in English and 390×844 in Arabic.
The report opened on the first opaque node, and **View source** jumped to
`task_editor.ui.lua`, line 23, column 11. The report exported the design and
source ranges to a new directory. Both locales produced identical files, and
SHA-256 verification confirmed the original project files retained their
bytes. The Designer workflow test also covers the report and keyboard source
jump at 390×844, including stable excerpts after the source file changes,
report reopening, and preservation of the current report when a scoped read
is rejected.

The C++ import fixture recovers Designer’s generated settings form and a
handwritten view with direct attachments, simple checked wrappers, runtime
branches, a loop, and unresolved helper and external references. The
installed CLI also recovered the six workspace slots from the IDE’s
generated `create_workspace` factory. An install without the parser
dependencies returned the documented C++ import diagnostic.

The installed Designer imported the handwritten Toolkit Canvas example
`examples/canvas_demo/main.cpp` at Toolkit `0b1b4b4`. This run used
Tree-sitter 0.26.3, C++ grammar 0.23.4, UI 0.34.14, Toolkit 0.22.15, and
Toolkit Lua 0.9.0. The report classified three nodes as complete, three as
partial, and one as opaque. **View source** jumped from the adaptive box
placeholder to line 222, column 17. The 1366×768 Wayland run used a 390×844
preview and both Toolkit choosers through a portal fixture. Its exported
copy matched the CLI bundle and SHA-256 confirmed the original project
files retained their bytes. The C++ output compiled and the Lua output
loaded through the installed adapter. Both rendered the recovered heading
and animation button.

Designer opens a chooser for files with multiple recoverable C++ views. It
lists each factory by name, line, and column so overloads can be told apart.
Closing the chooser keeps the current design. Selecting a factory uses the
captured source and the recovery result shown by that location. The CLI
accepts a unique function name. Arbitrary helper code, runtime branches, and
custom widgets remain source-linked placeholders. The static import reads the
selected file without following its includes or reading the compilation
database.

The staged Designer listed `create_workspace`, `create_settings`, and
`create_details` from the generated application header. English and Hebrew
ran at 1366×768, German at 390×844, Arabic at 768×1024, and Russian at
766×1022. Escape kept the open design. Reopening and moving down to the
second factory imported Settings with Enter. An external edit made while
the chooser was open stayed on disk, and the design, report, C++, and Lua
exports matched the CLI bundle from the original bytes in all five locales.
Both hosts mounted the recovered settings heading and navigation button.
The run used Tree-sitter 0.26.3, C++ grammar 0.23.4, UI 0.37.2, and Toolkit
0.24.0. The document test covers duplicate function names and distinct source
offsets, malformed source, no recoverable view, and parser availability.
[Document test](../tests/document_test.cpp)

**Export code with report…** writes the applied design, original recovery
report, and generated `view.hpp` and `view.ui.lua` into one new folder.
`--with-code` produces the same four files from the CLI. Both targets mounted
the recovered Toolkit To Do and Canvas examples at Toolkit `9fd53fa` with UI
0.37.2 and Toolkit Lua 0.10.0. The staged To Do export matched the CLI bytes
and refused a second write over the existing folder in all five locales
across the phone, tablet, and laptop reference sizes. The tests cover the
report's node IDs and source ranges and preserve the original source bytes.
[Lua import test](../tests/import_lua_test.py) · [C++ import test](../tests/import_cpp_test.py)

## 5. Extend the IDE after the shell

1. Complete the lazy workspace tree and document registry. Handle selection,
   refresh, inaccessible directories, and stale results.
2. Integrate editing, undo, save, external changes, and closing a dirty document.
   Inspect the editor's existing integration points before extracting reusable
   behavior from `plainroot-editor`.
3. Finish Markdown and Canvas integration, including scrolling, tab state, empty
   and error states, and accessible keyboard equivalents for supported actions.
4. Add language identification and shared UTF-8 highlight spans. Start with C++
   and then Lua. Preserve plain-text viewing for unsupported languages. Add LSP
   diagnostics and navigation after document identity and edit versioning work.
5. Add user-invoked build and run workflows, diagnostics navigation, and
   cancellation. Follow the existing IDE agent and workspace-policy milestones.
   Keep Agent Memory optional. [IDE roadmap](https://github.com/LineageWorks/plainroot-docs/blob/main/plainroot-ide-roadmap.md)

## 6. Extend Designer after the core is proven

Expose scoped read access and typed MCP proposals over the same document
commands as the inspector. Require document ID, base revision, stable node IDs,
and typed operations. Validate the entire proposal, show its diff and preview,
and let the user accept it as one undoable transaction or reject it. Reject
stale revisions and ensure retries cannot apply an approved edit twice. Cover
accept, reject, stale revision, invalid reference, and duplicate delivery in
tests. [MCP tools specification](https://modelcontextprotocol.io/specification/2025-11-25/server/tools)

The installed Designer exercised this workflow with the MCP Python SDK 1.25.0
over stdio and a private same-user Unix socket. The scoped settings fixture
queued a new label and moved the Dark theme switch ahead of the Display name
field. A 1366×768 Wayland window presented the live candidate at a 390×844
preview size with the before and after values. The SDK read the unchanged
document and revision while the review was open. The owner accepted the
group, saved it, and restored both edits with one Undo. A fresh window
reopened the saved acceptance with both edits. The same run verified
explicit rejection, an invalid mixed batch, a stale proposal after Undo, and
duplicate delivery both before and after Undo. The transaction test also
checks a failed commit, request ID conflicts, and the published tool boundary.
[SDK probe](../tests/mcp_sdk_probe.py) · [Transaction test](../tests/proposals_test.cpp)

Designer owns its document, authoring commands, diagnostics, code generators,
and import reports. Toolkit and UI libraries own reusable native controls,
lifecycle, rendering, focus, and accessibility. Let the Designer and IDE exercise
new boundaries before extracting a shared API. Evaluate third-party adapters
after the built-in attachment cases work.

At each release, install into a clean prefix and build both hosts against
published dependencies. Compare generated and handwritten fixtures under the
same renderer, viewport, theme, and workload for frame time, idle wakeups,
memory, and reload latency. Record baselines before setting regression targets.
Exercise keyboard-only interaction, accessible names, scaling, and RTL layout.
Ship English source messages and complete German, Russian, Arabic, and Hebrew
catalogs in each app. Check catalog completeness and preview each locale in
the form and IDE shell. Keep versioned document fixtures, migration tests,
expected export output, and runtime parity checks in their owning repositories.
