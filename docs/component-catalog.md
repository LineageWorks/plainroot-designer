# Designer component catalog

Designer builds against Plainroot UI 0.37.2, Toolkit 0.22.21, Image 0.5.0,
and Source 0.1.2 or later. The current installed verification uses UI 0.37.2,
Toolkit 0.24.0, Toolkit Lua 0.10.0, and Render 0.16.4. The version notes below
record when each component contract was first qualified.
[Build requirements](../meson.build) · [Installed verification](roadmap.md#component-catalog-acceptance)

The original content and layout fixtures use UI 0.34.14. Mirrored callout
accents and the workbench tab callback require UI 0.34.16. Keyboard focus
and paging in the new scroll areas require UI 0.34.17.
Disclosure focus recovery and accessibility tree updates require UI 0.34.18.
Password clipboard protection requires UI 0.34.19.
Keyboard paging and unwrapped source in code blocks require UI 0.34.20.
Progress notifications and mirrored linear indicators require UI 0.34.21.
Tooltip dismissal and placement, and viewport-aware badge placement, require UI 0.34.22.
Bundled icon names and native icon-button and FAB sizing require UI 0.34.23.
Toolkit Lua 0.9.0 is the baseline for the original components. Cards and
checkboxes require Toolkit Lua 0.9.1. Callouts and dividers require Toolkit
Lua 0.9.2. Horizontal and two-axis scroll areas require Toolkit Lua 0.9.3.
Fixed grid, wrap, and adaptive box require Toolkit Lua 0.9.4.
Alignment, centered row, overlay, and editable adaptive axes require Toolkit
Lua 0.9.5.
Toolbar and split pane require Toolkit Lua 0.9.6.
Tabs and tab pages require Toolkit Lua 0.9.7.
View switcher bindings require Toolkit Lua 0.9.8.
Disclosure requires Toolkit Lua 0.9.9.
Radio groups, list boxes, and button groups require Toolkit Lua 0.9.10.
Search and password fields require Toolkit Lua 0.9.11.
Code blocks require Toolkit Lua 0.9.12.
Progress indicators require Toolkit Lua 0.9.13.
Tooltips and badges require Toolkit Lua 0.9.14.
Icon buttons, toggle icon buttons, and FABs require Toolkit Lua 0.9.15.
Button-group option icons require Toolkit Lua 0.9.16.
Split-button accessibility dispatch requires UI 0.34.24. Its Lua export
requires Toolkit Lua 0.9.17.
Generic form fields require UI 0.34.25 for multiline supporting text and
Toolkit Lua 0.9.18 for matching single-line byte limits.
Pagination and Carousel require UI 0.34.26 for native page observation
and Toolkit Lua 0.9.19 for exported views.
Chips use UI 0.34.27 for bundled checkmark and remove symbols. Their
Lua export requires Toolkit Lua 0.9.20.
Date and time pickers use UI 0.34.28 for locale defaults, time limits,
keyboard dispatch, and change observers. Their Lua export requires Toolkit
Lua 0.9.21.
Links and rich text reuse the native UI controls. UI 0.34.29 and Toolkit
0.22.16 resolve styled fonts on demand. The Lua controls require Toolkit
Lua 0.9.22.
Image and standalone Icon use the native controls with explicit decorative
semantics. Lua export requires Toolkit Lua 0.9.23.
List and List item use native layout and accessibility roles. Their Lua
export requires Toolkit Lua 0.9.24.
Model-backed tables use the shared Toolkit snapshot contract in 0.22.17.
Lua export requires Toolkit Lua 0.9.25 for authored key types.
Repeat requires Toolkit 0.22.19 for key-only collections and Toolkit
Lua 0.9.26 for row selection and the authored repeat key type.
Navigation drawer and compact rail export require Toolkit Lua 0.9.27.
App bar and action menu exports use UI 0.34.31 for popup ownership,
Toolkit 0.22.21 for the complete icon catalog, and Toolkit Lua 0.9.28
for matching native composition.
Configure Designer with
`-Dlua_export_tests=enabled` to require the current adapter for the generated
view tests.

## C++ and Lua authoring

| Component | Authored properties and behavior | Evidence |
| --- | --- | --- |
| Row and column | Spacing in logical units and ordered children. The document root is a column. | [Nested layout fixture](../tests/nested.json) |
| Padding | Uniform logical inset and one child. | [Nested layout fixture](../tests/nested.json) |
| List and list items | Named ordered collection of items. Each item has a localized accessible name, a one-, two-, or three-line minimum height, flex weight, and ordered content at logical start and end. Add a checkbox or switch for item state and a button for named actions. Use List box for single selection with arrow-key navigation. | [Paired list fixture](../tests/list_view_test.cpp) · [Authoring workflow](../tests/design_workflow_test.cpp) |
| Card | Ordered children, a flex weight from 0 to 100, and filled, outlined, or elevated style. Automatic uses filled. | [Content fixture](../tests/content.json) · [Authoring workflow](../tests/design_workflow_test.cpp) |
| Callout | Ordered children, a flex weight from 0 to 100, and information, success, warning, or error tone. Automatic uses information. Add a label or wrapping paragraph to communicate the message. The accent follows the reading direction. | [Content fixture](../tests/content_view_test.cpp) · [Authoring workflow](../tests/design_workflow_test.cpp) |
| Vertical scroll area | One child that reflows at the available width. Preferred viewport width and height accept 0–4096 logical units. Zero uses automatic sizing. | [Nested layout fixture](../tests/nested.json) · [Scroll fixture](../tests/scroll.json) |
| Horizontal scroll area | One child at its intrinsic width, a preferred viewport width, a localized accessible name, and keyboard paging when content overflows. | [Scroll fixture](../tests/scroll_view_test.cpp) |
| Two-axis scroll area | One child, preferred viewport dimensions, and an optional fixed content extent. Set both content dimensions in 1–4096 logical units or use zero for both. Overflow supports keyboard paging on both axes. | [Scroll fixture](../tests/scroll_view_test.cpp) · [Authoring workflow](../tests/design_workflow_test.cpp) |
| Adaptive grid | Spacing, minimum column width, maximum columns, and ordered children. | [Nested layout fixture](../tests/nested.json) |
| Fixed grid | 1–12 equal columns, ordered children, horizontal and row spacing from 0 to 256 logical units, and flex weight. Columns follow the reading direction. | [Nested layout fixture](../tests/nested_view_test.cpp) · [Authoring workflow](../tests/design_workflow_test.cpp) |
| Wrap | Ordered children start new rows as space runs out. Set horizontal and row spacing independently and adjust the flex weight. | [Nested layout fixture](../tests/nested_view_test.cpp) |
| Adaptive box | Choose horizontal or vertical independently for compact and expanded widths. The default stacks children below the breakpoint and arranges them in a row at or above it. Edit spacing, breakpoint, and flex weight. Children retain identity and focus on resize. | [Nested layout fixture](../tests/nested_view_test.cpp) · [Composition fixture](../tests/composition_view_test.cpp) |
| Alignment | One child, with separate horizontal and vertical placement and a flex weight. Stretch fills the available extent. Start and end follow the reading direction horizontally. Top and bottom refer to the vertical edges. | [Composition fixture](../tests/composition_view_test.cpp) · [Authoring workflow](../tests/design_workflow_test.cpp) |
| Centered row | Up to three children, in logical start, center, and end order. The center child uses the midpoint when it fits between the sides. Insert an empty column to leave an earlier position open. Edit spacing and flex weight. | [Composition fixture](../tests/composition_view_test.cpp) |
| Overlay | Children share the available bounds and stack in insertion order. The last child appears in front. Use Alignment for placement within a layer, and the outline to select lower layers in Designer. | [Composition fixture](../tests/composition_view_test.cpp) |
| Toolbar | Localized accessible name, ordered children, flex weight, and optional alignment of the last child to the logical end. Use a Row as the last child to keep trailing actions together. The toolbar wraps at compact widths. | [Shell layout fixture](../tests/shell_layout_test.cpp) |
| Split pane | Two ordered children, a horizontal or vertical axis, first-pane share from 0–100%, minimums from 0–4096 logical units, divider size from 1–64, and flex weight. Horizontal splits place the first pane at logical start. Empty positions in a draft export as empty containers. | [Shell layout fixture](../tests/shell_layout_test.cpp) · [Authoring workflow](../tests/design_workflow_test.cpp) |
| Tabs and tab pages | A named group, ordered tab pages, a choice of initial tab, and flex weight. Pages have a localized label and one content child. Add Tabs to start with one page. Select a page or its content in the outline to reveal it in the preview. | [Tab fixture](../tests/tabs_view_test.cpp) · [Authoring workflow](../tests/design_workflow_test.cpp) |
| View switcher | A named group whose direct children are pages. The initial page follows its stable ID across reorder. Set a unique page binding, flex weight, and either an instant change or a 200 ms crossfade. Select a page in the outline to preview it. | [View switcher fixture](../tests/switcher_view_test.cpp) · [Authoring workflow](../tests/design_workflow_test.cpp) |
| Disclosure | A localized heading, ordered body children, a flex weight, an initial expanded state, and an optional direct button child as the header action. The action stays visible at the logical end when collapsed. Select a body widget in the outline to reveal it in Preview. | [Disclosure fixture](../tests/disclosure_view_test.cpp) · [Authoring workflow](../tests/design_workflow_test.cpp) |
| Responsive view | Compact and wide children, with a logical-width breakpoint. | [Nested layout fixture](../tests/nested_view_test.cpp) |
| Label | Localized text and 15 typography roles across Display, Headline, Title, Body, and Label. Choose a family and size in the inspector, or leave the native default with Automatic. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Content fixture](../tests/content_view_test.cpp) |
| Paragraph | Wrapping plain UTF-8 text with line breaks. The outline label identifies the node in Designer. The paragraph body gets its own gettext context. | [Content fixture](../tests/content_view_test.cpp) |
| Code block | Read-only UTF-8 source of up to 2048 bytes with spaces and line feeds, a localized accessible name, 1–100 preferred visible lines, 0–4096 logical units of preferred viewport width, and flex weight. Zero width uses the native default. Long lines retain their indentation and can be selected and scrolled in the generated host. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Paired code block fixture](../tests/code_block_view_test.cpp) |
| Progress indicator | Standard linear or circular shape, a localized accessible name, an initial percentage from 0 to 100, optional indeterminate state, flex weight, and a distinct progress binding ID. Omit the ID to derive it from the node ID. The preview shows a static sample. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Paired progress fixture](../tests/progress_view_test.cpp) |
| Tooltips | Optional plain text or a title and wrapped details on action buttons, switches, and checkboxes. The text or title is a single line of up to 160 UTF-8 bytes. Optional details allow line breaks and up to 512 bytes. Each string has a stable translation context. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Paired tooltip and badge fixture](../tests/attachments_view_test.cpp) |
| Badges | Action buttons accept a localized status description of up to 160 UTF-8 bytes. An optional single-line label of up to 16 bytes produces a labeled badge. A description alone produces a dot. Placement follows the reading direction. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Paired tooltip and badge fixture](../tests/attachments_view_test.cpp) |
| Icon button | Bundled icon, localized accessible name, a named action, flex, and optional tooltip and badge. | [Paired icon action fixture](../tests/icon_actions_view_test.cpp) |
| Toggle icon button | Bundled icon, localized accessible name, initial checked state, stable boolean binding, flex, and optional tooltip and badge. | [Paired icon action fixture](../tests/icon_actions_view_test.cpp) |
| Split button | A localized caption, separate primary and secondary action IDs, button style, flex, and an optional tooltip and badge. Enter or Space and the leading segment dispatch the primary action. Down and the trailing segment dispatch the secondary action. The host provides the options menu or other destination. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Paired action fixture](../tests/icon_actions_view_test.cpp) |
| Floating action button | Bundled icon, a localized accessible name and a named action. The standard and large faces are 56 and 96 logical units. The extended form displays its localized label with an optional icon. All forms accept flex, tooltips, and badges. Use Alignment and Overlay to place a FAB over page content. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Paired icon action fixture](../tests/icon_actions_view_test.cpp) |
| Divider | Horizontal or vertical orientation and the theme's outline color. Automatic uses horizontal. The outline label identifies the node in Designer. | [Content fixture](../tests/content_view_test.cpp) · [Authoring workflow](../tests/design_workflow_test.cpp) |
| Text field | Localized label and accessible name, initial text, and a stable string binding. | [Settings fixture](../tests/generated_view_test.cpp) |
| Text area | Localized label, accessible name and optional single-line placeholder, multiline initial text, 1–100 visible lines, 1–2048 UTF-8 bytes, and a stable string binding. The byte limit also applies to the initial text. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Content fixture](../tests/content_view_test.cpp) |
| Search and password fields | Localized caption and optional placeholder, a 1–2048 UTF-8 byte limit, a local string binding, and an optional Enter action ID. Search supports initial text. Passwords start empty, mask the entered text, and keep it out of clipboard selections. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Paired field fixture](../tests/field_variants_test.cpp) |
| Dropdown | Localized label and up to 64 ordered options, each with a localized caption and unique signed 32-bit value. The initial choice must be an available value. Reordering keeps the values, and both hosts report a change through the numeric binding. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Content fixture](../tests/content_view_test.cpp) |
| Radio group, list box, and button group | One selected option, a localized group label, ordering, stable signed option values, and flex. Radio groups and list boxes add row spacing. Button groups accept an optional bundled leading icon per option and follow the reading direction. Each group exposes one tab stop and reports selection changes through a numeric binding. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Paired selection fixture](../tests/selection_view_test.cpp) |
| Validated text field | Text field with a localized required-field message and host-triggered validation. | [Nested form fixture](../tests/nested_view_test.cpp) |
| Assist and suggestion chips | Localized text and accessible name, named action, and flex. Native activation dispatches the action by keyboard or pointer. | [Paired chip fixture](../tests/chips_view_test.cpp) |
| Filter chip | Localized text and accessible name, initial selected state, an optional checkmark, stable boolean binding, and flex. A synchronized state change is reported through the binding. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Paired chip fixture](../tests/chips_view_test.cpp) |
| Input chip | Localized text and accessible name, named removal request, and flex. The close target follows reading direction. The host decides whether to remove the value. | [Paired chip fixture](../tests/chips_view_test.cpp) |
| Pagination | Localized name and navigation labels, unsigned page count, zero-based initial page, flex, and a named native widget binding. Count zero shows an empty indicator and disables both buttons. Hosts may change the count and observe the clamped selection. | [Paired paging fixture](../tests/paging_view_test.cpp) |
| Carousel | Ordered child slides, a stable initial slide ID, localized name and buttons, flex, and a named native widget binding. Navigation respects reading direction and the UI motion preference. Preview reveals slides from the outline while native navigation remains disabled. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Paired paging fixture](../tests/paging_view_test.cpp) |
| Date picker | Initial Gregorian civil date, optional inclusive limits, optional today marker, Gregorian, Islamic Civil, or Hebrew presentation, and automatic or explicit first weekday. Calendar labels use the UI locale. The accessible name, flex weight, and native widget binding are authored. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Paired picker fixture](../tests/date_time_view_test.cpp) |
| Time picker | Initial wall-clock value and optional inclusive same-day limits at minute precision. Supports 12- or 24-hour display, an initial dial or keyboard mode, localized mode and period labels, an accessible name, flex weight, and a native widget binding. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Paired picker fixture](../tests/date_time_view_test.cpp) |
| Link | Localized label, named host action, and flex weight. Tab focuses the link and Enter invokes the host. The host resolves the destination. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Paired rich text fixture](../tests/rich_text_view_test.cpp) |
| Rich text | Accessible name, flex weight, and up to 32 ordered spans with stable IDs and a combined source limit of 2048 bytes. A span has localized text, optional emphasis or decoration, and an optional host action. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Paired rich text fixture](../tests/rich_text_view_test.cpp) |
| Form field | One stable typed text field or text area, localized caption and supporting text, optional required-input message, spacing from 0 to 64 logical units, and flex. The form assigns its caption to the native input's accessible name. Each input owns its sample and local text binding. | [Authoring workflow](../tests/design_workflow_test.cpp) · [Paired form fixture](../tests/form_fields_view_test.cpp) |
| Switch | Localized label, initial checked state, and a stable boolean binding. | [Settings fixture](../tests/generated_view_test.cpp) |
| Checkbox | Localized label and accessible name, initial checked state, and a stable boolean binding. Keyboard activation reports the new value once. | [Content fixture](../tests/content_view_test.cpp) · [Authoring workflow](../tests/design_workflow_test.cpp) |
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

The field fixture checks UTF-8 edit limits, Tab focus, the string bindings,
and a single Enter action on release. It exercises repeated key-down events
and a change of focus between press and release. The password field emits
the same masked glyphs for different synthetic values of the same length,
exposes an empty clipboard selection, and keeps the accessibility value
empty. Both generated hosts pass at the three reference sizes in English
and Arabic under light, dark, and high-contrast themes.

The Lua loader rejects authored password defaults, external state keys,
shared field bindings, and labels bound to a password. A named submit
action requires the host's callback. The C++ and Lua import tests recover
the authored field settings and report an existing password default without
copying it into the design or report. [Field fixture](../tests/field_variants.json) · [Paired host test](../tests/field_variants_test.cpp)

The installed Designer opens the field fixture in Wayland. Its installed
localization runtime resolves both palette labels in English, German, Russian,
Arabic, and Hebrew. The installed exporters reproduce the fixture outputs and
both import commands recover the field settings without changing their sources.

The selection fixture checks signed option values, initial selection without
a callback, one tab stop per group, arrow and Home/End selection, mirrored
button order, row spacing, and flex on resize. Both exports pass at the
three reference sizes under light, dark, and high-contrast themes in English
and Arabic. The Lua host rejects unknown and fractional updates without
losing the previous selection. It also rejects duplicate option values,
missing initial choices, and out-of-range spacing during load.

The authoring workflow adds all three groups, sets their initial choices in
the shared inspector, and checks the selected option after reopening.
Installed previews showed the authored choices in Hebrew on the phone
profile, Arabic on the tablet, and English on the laptop. Both installed
importers recovered the options and their values, spacing, and flex.
With UI 0.34.23 and Toolkit Lua 0.9.16, the inspector saves an optional
bundled icon with its option. Both installed importers preserve it and
leave the source bytes intact. At 1366×768 in high contrast, both hosts draw
it before the label in English and Arabic. The fixture also covers a text-only
option between two icon options and rejects unknown icons in the design model.
Application extraction records a separate gettext context for each option
based on its stable value. [Fixture](../tests/selection.json) · [Paired host test](../tests/selection_view_test.cpp)

The content fixture compares display and body label sizes and the rendered faces
of the default filled and text buttons. It activates the text button by
keyboard and checks the named action in both targets. The authoring workflow
checks keyboard selection, Apply, preview, undo and redo, and save and reopen.
Installed Wayland previews of this fixture were reviewed with the Designer
window at 390×844 in Arabic, 768×1024 in Hebrew, and 1366×768 in English.
The installed exporter reproduced the C++ and Lua fixture bytes and the
committed IDE shell bundle.

The content fixture now checks the three card styles, their child structure
and relative widths, and a keyboard edit of a checked checkbox in both
generated hosts at the reference phone, tablet, and laptop sizes. It uses
light, dark, and high-contrast themes and English, Arabic, and Hebrew
layout directions. The authoring workflow inserts a Card, selects its
Outlined style and flex weight, inserts a Checkbox as its child, and applies,
undoes, redoes, saves, and reopens the checked default. The installed Designer
opened the updated fixture in English on the laptop profile and Arabic on the
tablet profile. The staged C++ and Lua exports matched the test fixtures
byte for byte. Importing them recovered the three card styles, flex weights,
and checked child control.

The content fixture also checks both divider axes and the four callout
accents at the inline start in both generated hosts, using the same three
sizes, themes, and layout directions. The authoring workflow changes a
divider to vertical, adds a warning callout with a paragraph, and reopens
the saved preview. The document test rejects unsupported tones and children
under a divider.

The installed Designer showed the mirrored accents in an Arabic tablet
session and the left-side accents in an English laptop session. Both
installed import paths recovered the divider orientations, callout tones,
and wrapped body text from the generated files. The import reports flag
translation context metadata for review.

The scroll fixture checks preferred viewport height, fixed content width,
clipping, vertical and horizontal keyboard paging, and vertical wheel
input inside a nested horizontal area. An empty scroll area stays out of
the keyboard focus order. Both generated hosts run at all three reference
sizes in English and Arabic with light, dark, and high-contrast themes.
The authoring workflow rejects a fixed extent with only one dimension
and saves both dimensions when supplied. The installed Designer showed
the scrollbar placement in English on the laptop profile and in Arabic
on the tablet profile. Its CLI reproduced both fixture exports and
recovered scroll kinds, names, extents, and nesting from each file.
[Scroll fixture](../tests/scroll.json) · [Paired host test](../tests/scroll_view_test.cpp)

The nested layout fixture checks the fixed grid's column widths and row
spacing, wrapping based on the laid-out text widths, and the adaptive box
at 599 and 600 logical units. Both generated hosts retain focus through the
adaptive layout change and dispatch the focused button's action once. The
fixture runs at all three reference sizes under light, dark, and high-contrast
themes in English and Arabic. The installed 390×844 preview showed the
compact stack and mirrored cell placement on the English laptop and Arabic
tablet profiles. Both installed import paths recovered the three layouts,
their settings, and ordered children. The authoring workflow rejects a
zero column count before saving and reopening a valid grid.
[Nested fixture](../tests/nested.json) · [Paired host test](../tests/nested_view_test.cpp)

The composition fixture checks start, center, end, and stretch in both
directions, midpoint placement in a centered row, and focus retention
when the adaptive axes change at 600 logical units. It places an overlay
inside a scroll area and checks drawing clips, Tab order, and pointer
activation of its front layer. Both export targets pass at the three
reference viewport sizes under light, dark, and high-contrast themes.
The authoring workflow applies alignment by keyboard, reopens the design,
and checks that the component uses the full preview width and its flex
weight distributes the available height. The installed C++ and Lua
importers recover the alignment choices, adaptive axes, and child order.
[Composition fixture](../tests/composition.json) · [Paired host test](../tests/composition_view_test.cpp)

The shell layout fixture verifies that the toolbar wraps its trailing
action group at 390 logical units and aligns it to the end at all three
reference sizes. Tab order follows the authored order after wrapping.
A 40% horizontal split honors its minimums at compact width, and the
vertical split uses its authored divider and ratio. Arrow keys resize
both splits in the exported hosts. The Designer workflow rejects a
zero-size divider, saves and reopens the two panes, and preserves the
authored ratio while the preview divider has keyboard focus.
The installed Designer preview showed the wrapping group and mirrored
split placement in English and Arabic. Both installed importers recovered
the toolbar group, named split panes, authored dimensions, and the empty
container exported for the unfinished second pane.
[Shell layout fixture](../tests/shell_layout.json) · [Paired host test](../tests/shell_layout_test.cpp)

The tab fixture starts on the authored Editor page. It checks arrow-key
selection in both directions, focus moving between the tab strip and
page controls, and draft text retained after returning to the Editor.
Both exports pass at the three reference sizes under light, dark, and
high-contrast themes. Installed English and Arabic previews opened the
same initial page. The C++ and Lua importers recovered page titles, order,
and initial selection. The document test covers reorder, moving or deleting
the initial page, and ID remapping inside an application partial. Reordering
preserves the chosen page. Moving it to another group or deleting it
restores the first-page default.
[Tab fixture](../tests/tabs.json) · [Paired host test](../tests/tabs_view_test.cpp)

The switcher fixture verifies the initial page, explicit and generated
bindings, invalid selections, outgoing drawing during a crossfade, focus
transfer, reduced motion, and draft retention. Both hosts pass at 390×844,
768×1024, and 1366×768 in English and Arabic under light, dark, and
high-contrast themes. The authoring workflow rejects malformed binding names,
reveals the selected page, and reopens with the saved initial page. The
installed Designer opened the same initial page in an English laptop session
and an Arabic tablet session. Both installed importers recover the selected
page, binding, and transition.

Generated C++ exposes `active_page` and `select_page`. Toolkit Lua exposes
`plainroot_toolkit_lua_view_get_active_page_v1` and
`plainroot_toolkit_lua_view_select_page_v1`. Each takes a binding unique within
the mounted view. An empty binding field generates `page_<node ID>`.
Hosts select pages by zero-based index and supply any navigation controls.
[Switcher fixture](../tests/switcher.json) · [Paired host test](../tests/switcher_view_test.cpp)

The disclosure fixture checks both initial states, keyboard expansion,
dispatch of the header action while collapsed, focus returning to the header,
draft retention after reopening, and the exposed accessibility children.
Both generated hosts run at all three reference sizes in English and Arabic
under light, dark, and high-contrast themes. The authoring workflow saves
the selected header action and expanded state. The document test verifies
that the button follows its stable ID through reorder and partial expansion,
and that moving it out or deleting it clears the reference. Installed previews
showed the header action on the logical end and both authored states in
Hebrew at phone size, Arabic at tablet size, and English at laptop size.
The installed C++ and Lua importers recovered the header button's style and
command and both expanded states. The Lua host rejected a body child and
an out-of-range index as header actions.
[Disclosure fixture](../tests/disclosure.json) · [Paired host test](../tests/disclosure_view_test.cpp)

Rows, columns, padding, cards, labels, and buttons accept a whole-number flex weight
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
Code block source stays byte-for-byte across both exports and static imports.
The localized accessible name uses the widget's stable message context. Code
blocks use the UI code styling. Language-specific styles belong to the host's
source-view integration. The paired host fixture checks narrow-window
allocation, horizontal and vertical keyboard paging, and source selection in
light, dark, and high contrast in both reading directions.
The installed CLI reproduces both fixture outputs and imports them into new
designs with the source files intact. The paired host compiles from the installed
headers and loads the Lua descriptor through the installed adapter. Application
message extraction includes the caption and preserves the source as literal text.

C++ hosts obtain the indicator from `progress_indicator(host, binding)` and
Lua hosts from `plainroot_toolkit_lua_view_get_progress_indicator_v1`.
Both update the borrowed widget through the native UI APIs on the UI thread.
The paired fixture checks both shapes, RTL fill, reduced motion, and the
accessibility value and busy notifications at the three reference sizes.
Setting a finite fraction from 0 through 1 makes the progress determinate.
An invalid update preserves the last value, and reload restores the authored state.
The installed CLI round-trips both generated views with the original files
intact. Both hosts run against the installed SDK. A rejected Lua reload keeps
the live widget and its current value when the replacement has a bad value,
duplicate binding, unsupported shape, or invalid mode.

The Designer preview keeps action controls inert and attaches tooltips to
their selection frames. Generated hosts show tooltips after a hover or
keyboard focus delay. Escape dismisses the tooltip without moving focus.
The native fixture checks placement on a scaled anchor and verifies both
badge variants at viewport edges. The badge description takes precedence in
the accessibility snapshot when both properties are set. Both static
importers preserve the authored strings and leave the source files intact.
The paired hosts run from the installed SDK. A Lua reload with a missing
title or badge description, a blank badge label, or an unknown tooltip
option leaves the current view mounted.

The icon action fixture uses the bundled registry for all icon IDs and checks
40-unit icon buttons, 56- and 96-unit FABs, and the two extended forms at the
three reference sizes under light, dark, and high contrast. It checks RTL
icon and label order, pointer and keyboard actions, the toggle's boolean
event and reset, and inherited tooltip and badge descriptions. Both exports
round-trip through the installed CLI and run against the installed SDK. The
pinned IDE shell focus and action parity test passes against the same UI
and Toolkit Lua versions.
An invalid Lua reload preserves the mounted view and its current toggle state.
The installed application exporter also rejects an icon action that references
a missing route.

The split-button fixture exercises tab focus, Enter and Down, leading and
trailing pointer activation, and the accessibility Default and Expand
actions in English and Arabic at 390×844. It checks the exact command
sequence for C++ and Lua. The Lua host rejects an unregistered secondary
command and dispatches both registered commands after reload. The authoring
workflow checks duplicate-action validation, save, and reopen. Both static
importers recover the two action IDs. The application validator checks
route and dialog targets referenced by either ID.

The paired form fixture checks single-line and multiline input roles,
caption-derived accessible names, supporting text, inspector spacing,
required and optional behavior, byte limits, and correction after validation
in both hosts. The inspector changes the input type without changing its ID.
The document rejects a missing or incompatible child. Rule authoring covers
the required-input check. Hosts can add domain-specific validation when they
handle the submit action.

The paging fixture checks initial selection at 390×844, 768×1024, and
1366×768 under light, dark, and high contrast in both reading directions.
It exercises native keyboard navigation, clamping and empty state, and the
exact page-change events. The reduced-motion theme displays the incoming
slide immediately. A Lua reload recreates the authored selection and both
static importers recover the page bounds, labels, bindings, and selected slide.

All four chip types accept tooltips and badges through the shared
attachment properties. The paired fixture checks the checkmark and close
glyph placement, selected state, and authored captions at 390×844,
768×1024, and 1366×768 under light, dark, and high contrast in both reading
directions. It verifies keyboard dispatch, that the input-chip label click
leaves the chip in place, and that the trailing target requests removal.
Both static importers recover the chip types, action IDs, and filter state.
The authoring workflow checks blank-canvas focus and direct focus on the
inserted outline row as the palette grows.

Enter dates as `YYYY-MM-DD` and times as 24-hour `HH:MM`, including for
a picker displayed in 12-hour format. Leave either limit blank to omit
it. Preview displays the authored selection with interaction disabled.
Generated C++ hosts use `date_time_picker(host, binding)`. Lua hosts use
`plainroot_toolkit_lua_view_get_date_time_picker_v1`. Both return borrowed
native widgets. The host reads or writes the selected value using the UI
picker APIs, can register a change observer, and owns timezone conversion.
An authored today marker is a civil date supplied by the design.

The paired [picker test](../tests/date_time_view_test.cpp) renders both
exports at 390×844, 768×1024, and 1366×768 with light, dark, and high
contrast themes in English, German, Russian, Arabic, and Hebrew. It
exercises keyboard selection, localized calendar presentation, bounds,
user-change callbacks, and fresh authored selections after a Lua reload.
The authoring workflow checks inspector validation and save and reopen
with an Islamic Civil calendar. Both static importers recover the picker
properties and preserve the input files.

With UI 0.34.28 and Toolkit Lua 0.9.21 installed in the staged SDK, the
installed Designer CLI produced byte-identical fixture exports. The C++
application header compiled against the installed headers and the Lua
application view passed the paired picker test. The installed Designer
opened the fixture and presented a frame in the Arabic Wayland session.

Paragraph input accepts line feeds and reports unsupported characters in the
inspector before updating the preview.

The rich text inspector adds, removes, and reorders spans while preserving the
IDs of retained spans. Span translation contexts use their IDs and remain
stable across reorder. Preview displays standalone and inline links as part
of the layout. In generated views Tab reaches each linked span and Enter
dispatches its action. The generated host decides how to handle the action.

The rich text fixture verifies C++ and Lua action dispatch, localized span
contexts, and rendering at 390×844, 768×1024, and 1366×768 in both reading
directions with light, dark, and high contrast themes. Both static importers
recover the authored spans and preserve the source. Lua import reports a
control with repeated span IDs as opaque. The Lua runtime rejects
unregistered link actions.

The installed CLI round-tripped the fixture in both targets. Its generated
application header compiled against the staged SDK, the Lua view dispatched
the same commands, and the message catalog retained each span context.

Designer resolves emphasis fonts when a preview first uses a style. Five
alternating launches of the legacy settings form on the Dell Vostro 5590
reference laptop used the same staged libraries in the desktop Wayland session.
Timing ran from process launch through the first surface frame callback after
a buffer attachment. Peak RSS came from `VmHWM` at that callback. The previous
build measured medians of 265 ms and 191.4 MiB. The build with deferred font
resolution measured 264 ms and 191.9 MiB, within the 400 ms and 225 MiB
baseline targets.

## Repeat templates

Add Repeat to create a row template, then choose a collection ID, a text,
signed 64-bit, or unsigned 64-bit key, spacing, and flex weight. The template
may contain Labels, Buttons, Row selection controls, and supported layout
containers including Row, Column, Wrap, Adaptive box, Card, Padding, and
Alignment. Preview uses one template instance and the authored sample
captions and checked state.

Assign a model field ID to a label or button to read text from the item.
Row selection uses a Boolean model field and a native checkbox with a
localized caption. Each button or selection change dispatches its named
action with the stable item key. Hosts process the command and publish their
updated collection after event dispatch. The view keeps native row identity
and local interaction state for unchanged records and recovers focus after
reorder, update, and deletion. A collection can also use keys alone.

C++ hosts use `Host::row_action` and
`set_repeat_collection(host, "repeat_1", snapshot)`, with the generated
repeat ID for the mounted view. Give each mount its own Host. It owns the
controllers and stays alive through widget teardown. Lua hosts register the same collection
using the view options, define each keyed action with one `item_key`
argument of the authored key type, and publish snapshots with
`plainroot_toolkit_lua_view_set_collection_v1`. The Lua adapter applies its
configured expanded-widget budget. Routed exports declare the combined
table and repeat collection schema.

The paired test checks model text, checked state, stable text key delivery,
reorder, replacement, invalid snapshots, and focus after removing rows. It
runs in LTR and RTL with the three reference sizes and theme presets.
Static Lua import recovers the template and its bindings. It derives a
sample caption for a model-backed label from the field ID. Static C++
import retains a source-linked placeholder for the compiled row builder.

On the staged Wayland install, open `tests/repeat.json`, select the
`title` label, and use the keyboard to inspect it. Change Model field ID
to `headline`, apply, save, and export both targets. The saved design and
both exports matched across the 390×844 English phone, 768×1024 Arabic
tablet, and 1366×768 English laptop sessions. The staged native fixture
compiled against installed headers and ran with Toolkit and UI. The Lua
fixture loaded the installed adapter. Both also mounted a row whose
snapshot contained only a key.

[Repeat fixture](../tests/repeat.json) · [Paired test](../tests/repeat_view_test.cpp) ·
[Authoring workflow](../tests/design_workflow_test.cpp)

## Tables

Author a collection ID, a text, signed 64-bit, or unsigned 64-bit item key,
and up to 32 columns. A column has a distinct model text field ID, a localized
header, and a width weight from 0 to 100. At least one weight must be
positive. Reordering columns keeps their field IDs and translation contexts.
Preview cell text supplies one sample row in Designer. The saved design
retains the sample. Generated views and message catalogs contain the
runtime projection and headers.

The Table presents read-only rows in host-supplied order. It uses a
horizontal viewport when the columns overflow. Focus the viewport and press
Shift+Page Up or Shift+Page Down to scroll across the columns.
Applications own row ordering and any selection or editing interactions.

For generated C++, call `set_table_collection(host, "table_1", snapshot)`
with the table's generated ID after mounting. Call it again to publish a new
snapshot. Lua hosts register an initial collection in the view options and
publish changes with `plainroot_toolkit_lua_view_set_collection_v1`.
Use the shared descriptors from `plainroot/toolkit/model.h` in both hosts.
Application bundles declare the union of projected text fields for each
collection. Tables sharing an ID must agree on key type.

The paired test covers the empty table, projection by field ID, localized
headers, reorder, update, deletion, and rejection of duplicate or mistyped
keys while preserving the previous rows. It exercises keyboard scrolling
and both reading directions at the reference widths and theme presets.
The authoring workflow reopens the saved sample and checks its column order.
[Table fixture](../tests/table.json) · [Paired test](../tests/table_view_test.cpp) ·
[Authoring workflow](../tests/design_workflow_test.cpp)

The installed keyboard check opened the fixture on phone, tablet, and laptop
Wayland profiles and changed the first header to `path`. Saving preserved the
sample cells and all other properties. The three profiles produced identical
exports. The tablet check used Arabic. The installed CLI also generated a
routed bundle that passed Toolkit manifest validation. A separate C++ host
compiled and ran against the installed native libraries.

## Lists

Adding a List creates its first item. Select the list or a descendant
to insert another List item. Move an item in the outline to change its
order while retaining its design ID and the bindings of its children.
Place a flexible Column inside an item to stack its headline and supporting
text. A List can also be placed in a vertical scroll area for longer content.
Preview shows the list layout. The generated host dispatches a row's
checkbox or switch binding and any named button action.

The paired fixture checks native list roles, minimum heights, logical
ordering, and keyboard activation at 390×844, 768×1024, and 1366×768 with
light, dark, and high-contrast themes and both reading directions. Both
static importers recover the item variants, nested content, and actions.
[Design fixture](../tests/list.json) · [Paired test](../tests/list_view_test.cpp)

The installed Designer keyboard check opened the list fixture on the phone,
tablet, and laptop profiles. Select Archive row in the outline, open its
inspector, change the height from Two lines to Three lines, and save.
Compare the saved document with the fixture. Only that variant should
change. The tablet check used Arabic. Both exports also passed through the
installed CLI.

## Images and standalone icons

| Component | Authored properties and behavior | Evidence |
| --- | --- | --- |
| Image | Host resource ID, width and height from 1 to 4096 logical units, contain, cover or stretch fit, flex weight, and either a localized accessible name or decorative treatment. | [Paired media fixture](../tests/media_view_test.cpp) · [Authoring workflow](../tests/design_workflow_test.cpp) |
| Icon | Bundled symbol, size from 1 to 4096 logical units, semantic color, flex weight, and either a localized accessible name or decorative treatment. Directional glyphs follow the reading direction. | [Paired media fixture](../tests/media_view_test.cpp) · [Authoring workflow](../tests/design_workflow_test.cpp) |

Apply the image resource ID before choosing a preview sample. The sample
fills every Preview image with that ID for the current project session.
Changing or clearing the sample leaves the saved design and exports
identical. The design stores resource IDs only. A decorative image or icon
omits its Designer label from exported accessibility metadata and locale
messages. Static import gives it the default component label.

After mounting a generated view, the consuming host resolves resource IDs
and registers renderer image handles and pixel dimensions with the C++
`set_image_resource` helper or the Lua
`plainroot_toolkit_lua_view_set_image_resource_v1` function. Use one C++
`Host` per live view. Reapply values after rebuilding a view or refreshing
a Lua collection. The host keeps its handles available through the last frame
that references them. A resource awaiting resolution reserves its layout
geometry.

The installed Designer was exercised in a nested Wayland session at
1366×768 with `tests/media.json`. Open the inspector for Sample artwork,
choose a local raster sample, and replace it with a sample of a different
aspect ratio. Both images that share the `artwork` ID render the sample in
their authored fit modes. Clear the sample, save, and export C++ again to
check that the two preview operations leave the export byte-identical.
The paired fixture checks C++ and Lua rendering and accessibility in
both reading directions. Installed static imports recover the same
authored media properties. [Fixture](../tests/media.json) ·
[Paired media test](../tests/media_view_test.cpp)

## Host slots

| Capability | Baseline and ownership |
| --- | --- |
| Native slot | C++ and Lua export a stable, unique slot ID. The native baseline supplies the widget tree and Toolkit Lua 0.9.0 supplies slot lookup and view reload. The host owns its content and releases it before rebuilding the view. |
| Markdown | Export publishes a named slot. Designer renders sample Markdown through the optional `plainroot-ui-mdviewer` package, exercised at 0.2.0. The consuming host supplies document text and link policy. |
| Workspace tree | Designer previews an expandable in-memory folder through the native Tree. The IDE mounts its own Tree and owns workspace enumeration, lazy requests, and file actions. UI 0.34.14 supplies the Tree contract. |
| Editor pane | The inspector's sample text populates a focusable native text area in Designer. The IDE owns the mounted editor, its documents, and editing state. The hosted text-area fixture is qualified in C++ and Lua. |
| Canvas | Designer previews a sample diagram through Canvas2D, exercised with Render 0.16.4. The native slot test draws in both targets. The host owns drawing state, keyboard actions, and cleanup. |
| Workbench tabs | The IDE owns runtime document tabs through a slot. The activation callback it uses to attach and release native document content requires UI 0.34.16. Designer-authored tabs represent a fixed set of pages. |
| Window lifecycle and FileChooser | Toolkit 0.22.15 established the window and basic chooser integration. The consumer owns window creation, chooser requests, cancellation, and results. Layer windows, popups, additional modal toplevels, and portal operations such as multiple-file save stay with the host. |
| About, dialogs, and modal sheets | C++ and Lua application exports describe About, form dialogs, confirmations, and side and bottom sheets. The host uses Toolkit to present those fragments and manage focus. It supplies package-specific About data and owns adaptive information panels when a page needs one. [Application fixture](../tests/application_host_test.cpp) |
| Navigation and shortcuts | Toolkit 0.22.15 owns route transitions and shortcut dispatch. Toolkit Lua 0.9.0 loads generated routes and shortcuts. The host registers command targets and owns layout, user overrides, and persistence. |
| Task feedback | Toolkit 0.22.15 owns window feedback presentation. The host owns asynchronous tasks, status messages, progress, and snackbar deadlines and actions. |
| Snackbar | Toolkit 0.22.15 presents the window-scoped popup. The host chooses when to show or dismiss it and owns its deadline, localized message, and optional action. |
| Desktop tray | Host-owned desktop integration. The application creates a tray item, reacts to availability, and decides how activation affects its windows. The design can supply the page opened by the host action. |

Named slots can store an optional preview adapter and Editor sample text in
the design. The widget label identifies the preview and the slot ID identifies
the native attachment. Both generated targets leave the slot contents to the
consuming host.

### Graph and scripted canvas scenes

The optional `plainroot-toolkit-graph-view` 0.1.0 and
`plainroot-toolkit-lua-canvas` 0.1.0 packages expose host-mounted views for
graph models and Lua drawing scenes. Generated applications can attach either
through a named native slot. Direct authoring is pending a consumer workflow
that can qualify typed data, interaction, and reload in both targets. A slot
can use the bundled Canvas sample to reserve space in Preview. The consuming
application owns the graph model or the Lua scene and loads it at runtime.
This keeps the design preview independent of consumer scripts.

## Navigation drawer

Add a Navigation drawer to a view, then give its destinations labels,
optional bundled icons, and unique route IDs. Choose the initial
destination and set **Compact navigation rail** to show the labeled rail.
Use the selection editor to add, remove, and reorder destinations.
Each destination keeps its ID and translation context across reorder.
In a routed application, Designer checks that each route ID names a page
before saving or exporting. Standalone design hosts supply their own routes.

Both targets use the native navigation drawer. Up, Down, Home, and End
move focus while Enter and Space select a destination. The hosts receive
the existing `route.<id>` command when selection changes. Initial
selection in Preview or in a generated view creates no route event.
For example, a destination for the `settings` page sends
`route.settings` through C++ `Host::action` or the Lua action callback.
Lua typed action definitions declare these commands with no arguments.
Preview uses the authored selection and presentation.

The paired fixture checks selected and focused accessibility states,
logical-start placement, both native widths, and the same route event
sequence across the three reference sizes in LTR and RTL. It uses light,
dark, and high-contrast themes and rejects a missing Lua host action.
Static Lua import recovers both presentations and their routes. C++ import
reports the compiled route callbacks with source-linked drawer placeholders.

On the staged Wayland install, open the drawer fixture and inspect
**Primary navigation**. Rename its initial option from Home to
`workspace`, apply, save, and export both targets. The design and exports
matched at 390×844 in English, 768×1024 in Arabic, and 1366×768 in English.
The tablet and laptop runs used the matching Preview presets. The native
fixture compiled against installed Toolkit and UI headers. The Lua fixture
ran through the installed adapter. A routed export compiled the same drawer
in a two-page application and generated the same Lua view.

[Fixture](../tests/navigation_drawer.json) ·
[Paired test](../tests/navigation_drawer_test.cpp) ·
[Authoring workflow](../tests/design_workflow_test.cpp)

## App bar and action menus

Add **App bar** for a localized title, optional leading action, and up
to two trailing actions. Add an **App bar action** for a bundled icon,
accessible label, named command, and enabled state. Choose **Leading action**
in the bar inspector to assign one child to logical start. The other actions
retain their outline order at logical end. The choice follows the stable
widget ID through reorder.

Add **Action menu** as an app bar child for an icon-triggered overflow
menu, or add it on its own with an icon or text trigger. A menu contains
ordered **Menu item**, **Menu separator**, and **Submenu** nodes. Command
items have localized labels, named actions, and an enabled state.
Submenus accept up to two levels below their root menu. Empty menus and
branches with no available command have disabled triggers. In Preview,
select a menu or one of its entries to see the read-only menu layout beneath
the trigger. The generated hosts open native popups from those triggers.

Both exports dispatch the same command IDs, including routed commands
using `route.<id>`. Escape closes a submenu and focuses its parent item.
Activating a command closes the menu and returns focus to the trigger.
The paired fixture verifies logical placement, disabled entry and separator
skipping, focus return, command parity, and view teardown at three reference
sizes in light, dark, high-contrast, LTR, and RTL. Lua static import recovers
the title, leading slot, icons, and ordered menu tree. C++ static import
reports compiled bar and popup construction as source-linked placeholders.

In the staged Wayland install, open the fixture and inspect the
`Workspace` app bar. Change its title to `workbench`, apply, save, and
export both targets. The saved design and exports matched at 390×844 in
English, 768×1024 in Arabic, and 1366×768 in English. Both generated
hosts passed against installed libraries. The C++ fixture links Toolkit
and UI directly. A two-route application export compiled and emitted the
same workspace Lua view.

Select **More actions** in the Arabic tablet Preview and check the
overflow at logical end, including its separator and nested entries.
The current RTL text renderer displays the English fixture label `C++`
as `++C`. Menu placement and keyboard behavior follow the reading direction.

[Fixture](../tests/chrome.json) · [Paired test](../tests/chrome_view_test.cpp) ·
[Authoring workflow](../tests/design_workflow_test.cpp)

## Dependency and export diagnostics

Build Designer against the staged SDK with the Markdown viewer's pkg-config
file omitted from the search path. The authoring test checks that the reopened
form identifies the missing viewer in its preview. The installed app displayed
the same message in the legacy settings fixture at a 390×844 preview size in
a laptop-size Wayland session. The exported Markdown slot remains available
to the consuming host.

The unsupported-export test passes an unavailable `application.rs` member
to `--export-application-file` and an unsupported component kind to
`--export-application`. Both requests report an error and preserve their
inputs. The member check also preserves an existing export. The test passed
with and without the optional Markdown viewer.

The completed app bar and menus batch repeated both diagnostics with
UI 0.34.31, Toolkit 0.22.21 and Toolkit Lua 0.9.28. The isolated build
located the Lua adapter and C++ parser, reported the absent Markdown viewer,
and passed the workbench and unsupported-export tests.

Designer `44c6e25` repeated the check against UI 0.37.2, Toolkit 0.24.0,
and Toolkit Lua 0.10.0 with the Lua adapter and C++ parser required. All 42
tests available in the build without Markdown passed. The separate native
document slot lifecycle test requires the viewer and passed in the full SDK
build. Installed Wayland runs showed the Markdown placeholder and package
name at 390×844 in English and German, 768×1024 in Russian and Arabic, and
1366×768 in Hebrew. Workspace tree expansion, Editor pane focus, and Canvas
drawing still worked, and the C++ and Lua exports matched the full build
byte for byte.
[Workflow test](../tests/design_workflow_test.cpp) · [Native slot test](../tests/slot_lifecycle_test.cpp)
