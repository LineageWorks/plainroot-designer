# Designer component catalog

The catalog uses the installed Plainroot UI 0.34.14 and Toolkit 0.22.15 as the
verified native baseline, and Toolkit Lua 0.9.0 as the verified Lua baseline.
These are the versions used to qualify the entries below.

## C++ and Lua authoring

| Component | Authored properties and behavior | Evidence |
| --- | --- | --- |
| Row and column | Spacing in logical units and ordered children. The document root is a column. | [Nested layout fixture](../tests/nested.json) |
| Padding | Uniform logical inset and one child. | [Nested layout fixture](../tests/nested.json) |
| Vertical scroll area | One child with its own layout. | [Nested layout fixture](../tests/nested.json) |
| Adaptive grid | Spacing, minimum column width, maximum columns, and ordered children. | [Nested layout fixture](../tests/nested.json) |
| Responsive view | Compact and wide children, with a logical-width breakpoint. | [Nested layout fixture](../tests/nested_view_test.cpp) |
| Label | Localized text and 15 typography roles across Display, Headline, Title, Body, and Label. Choose a family and size in the inspector, or leave the native default with Automatic. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Content fixture](../tests/content_view_test.cpp) |
| Paragraph | Wrapping plain UTF-8 text with line breaks. The outline label identifies the node in Designer. The paragraph body gets its own gettext context. | [Content fixture](../tests/content_view_test.cpp) |
| Text field | Localized label and accessible name, initial text, and a stable string binding. | [Settings fixture](../tests/generated_view_test.cpp) |
| Text area | Localized label, accessible name and optional single-line placeholder, multiline initial text, 1–100 visible lines, 1–2048 UTF-8 bytes, and a stable string binding. The byte limit also applies to the initial text. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Content fixture](../tests/content_view_test.cpp) |
| Dropdown | Localized label and up to 64 ordered options, each with a localized caption and unique signed 32-bit value. The initial choice must be an available value. Reordering keeps the values, and both hosts report a change through the numeric binding. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Content fixture](../tests/content_view_test.cpp) |
| Validated text field | Text field with a localized required-field message and host-triggered validation. | [Nested form fixture](../tests/nested_view_test.cpp) |
| Switch | Localized label, initial checked state, and a stable boolean binding. | [Settings fixture](../tests/generated_view_test.cpp) |
| Button | Localized caption, a named action, and filled, filled tonal, outlined, elevated, or text style. Automatic uses the native default. The generated host dispatches the action. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Content fixture](../tests/content_view_test.cpp) |
| Slider and number stepper | Localized labels, finite range, step and aligned initial value. A shared named binding synchronizes matching controls. | [Nested form fixture](../tests/nested_view_test.cpp) |
| Application composition | Pages, dialog views, reusable partials with typed overrides, startup route, About metadata, and scoped shortcut defaults. The host registers commands, owns routes at runtime, and opens windows and dialogs. | [Application fixture](../tests/application_host_test.cpp) |

The content fixture emits the paragraph and text area at 390×844, 768×1024,
and 1366×768 under light, dark, and high-contrast themes. It exercises
left-to-right and right-to-left layout, the visible label and accessible input
name, localized message contexts, and a keyboard edit that reaches the UTF-8
byte limit in both generated hosts. The dropdown check opens the list with the
keyboard, cancels a candidate with Escape, then selects it and verifies one
numeric binding event in the authored option order.

The same fixture compares display and body label sizes and the rendered faces
of the default filled and text buttons. It activates the text button by
keyboard and checks the named action in both targets. The authoring workflow
checks keyboard selection, Apply, preview, undo and redo, and save and reopen.
Installed Wayland previews of this fixture were reviewed with the Designer
window at 390×844 in Arabic, 768×1024 in Hebrew, and 1366×768 in English.
The installed exporter reproduced the C++ and Lua fixture bytes and the
committed IDE shell bundle.

Rows, columns, padding, labels, and buttons accept a whole-number flex weight
from 0 to 100 in the inspector. In a linear parent, positive weights let
children share excess space and shrink when the available extent decreases.
Zero preserves the fixed-size default. The C++ import fixture preserves the
weight in both exports, and the Designer workflow checks the recovered
horizontal layout at the phone preview width.
[C++ import fixture](../tests/import_cpp_test.py) · [Authoring workflow](../tests/design_workflow_test.cpp)

Render 0.16.3 qualifies the wrapped bidirectional paragraph case. The Render
regression test checks word, space, and punctuation order across soft line
breaks. The installed Designer preview of [content.json](../tests/content.json)
was also reviewed at 390×844 in Arabic and Hebrew with the corrected library.
Paragraph input accepts line feeds and reports unsupported characters in the
inspector before updating the preview.

## Host slots

| Capability | Baseline and ownership |
| --- | --- |
| Native slot | C++ and Lua export a stable, unique slot ID. The native baseline supplies the widget tree and Toolkit Lua 0.9.0 supplies slot lookup and view reload. The host owns its content and releases it before rebuilding the view. |
| Markdown | Export publishes a slot. Markdown viewer 0.1.0 renders sample text when available. The consuming host supplies document text and link policy. |
| Workspace tree and editor | The IDE mounts native widgets and owns file enumeration, documents, and editing state. The native baseline supplies the Tree and text area. |
| Canvas | The native slot test uses Render 0.16.2 with the UI render callback to draw in both targets. The host owns its drawing state, keyboard actions, and cleanup. |
| File and folder chooser, window lifecycle, and feedback services | The Toolkit baseline owns integration with the desktop. The consumer owns invocations, results, and job state. |

## Pending authoring and qualification

These entries are audited against the native and Lua baselines above. A native
constructor or a Lua parser entry identifies an integration point. Qualification
also requires a Designer property mapping and a fixture for the chosen target.

| Family | Pending capability and reason |
| --- | --- |
| Composition | Alignment, centered row, fixed grid, adaptive box, wrap, and horizontal scrolling need typed placement, width and height limits, and logical-axis mappings. |
| Input | Checkbox, radio group, search, and password fields need state and accessible-label contracts. |
| Shell and navigation | Direct authoring of toolbar, split pane, tabs, view switcher, overlay, drawer and items, app bar, and action menus and items needs child-role rules and focus tests. |
| Content and collections | Cards, list and list items, list box and options, table and repeat need reusable authored structure or stable host model keys. The native Tree is currently a host integration. |
| Additional content | Disclosures, divider, link, callout, rich text spans, code block, image, and icons need authored properties and target qualification. Links and images also need host-provided activation and resource handling. |
| Actions and feedback | Chips, input chips, icon and toggle buttons, FAB and extended FAB, button group, split button, progress, snackbar, badges, and tooltips need typed action, state, or style properties. |
| Pickers and paging | Pagination, carousel, and date and time pickers need value contracts and keyboard, motion, and localized output fixtures. |
