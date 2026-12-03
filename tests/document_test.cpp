#include "design_document.hpp"
#include "application_design.hpp"
#include "cpp_import.hpp"
#include "view_export.hpp"

#include <algorithm>
#include <iostream>

using namespace plainroot::designer;

namespace {

bool maps_every_widget(const Document& design) {
  const auto sources = generate_views(design);
  if (!sources) return false;
  const auto complete = [&](std::string_view text, const std::vector<NodeSourceRange>& ranges) {
    return ranges.size() == design.nodes.size() && std::ranges::all_of(design.nodes, [&](const Node& node) {
      const auto range = std::ranges::find(ranges, node.id, &NodeSourceRange::node);
      return range != ranges.end() && range->begin < range->end && range->end <= text.size() &&
          find_source_node(ranges, range->end, range->begin) == &*range &&
          find_source_node(ranges, range->begin, range->begin) == &*range;
    }) && !find_source_node(ranges, 0, 0);
  };
  return complete(sources->cpp, sources->cpp_ranges) && complete(sources->lua, sources->lua_ranges);
}

bool finds_cpp_views() {
  constexpr std::string_view source = R"cpp(#include "missing.hpp"
int helper() { return 4; }
plainroot_ui_widget* screen(plainroot_ui_context* context) {
  return plainroot_ui_label_create_v1(context, "Main", 4, PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0);
}
plainroot_ui_widget* screen(plainroot_ui_context* context, int) {
  return plainroot_ui_label_create_v1(context, "Alternative", 11, PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0);
}
plainroot_ui_widget* unsupported(plainroot_ui_context*) { return nullptr; }
plainroot_ui_widget* details(plainroot_ui_context* context) {
  return plainroot_ui_label_create_v1(context, "Details", 7, PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0);
}
)cpp";
  const auto candidates = find_cpp_views(source, "views.cpp");
  if (!cpp_import_available()) return candidates.views.empty() && candidates.error == CppImportError::unavailable;
  if (candidates.error != CppImportError::none || candidates.views.size() != 3) return false;
  const auto& first = candidates.views[0];
  const auto& second = candidates.views[1];
  const auto& third = candidates.views[2];
  const auto first_offset = source.find("plainroot_ui_widget* screen");
  const auto second_offset = source.find("plainroot_ui_widget* screen", first_offset + 1);
  const auto chosen = import_cpp_view(source, "views.cpp", "details");
  const auto malformed = find_cpp_views("void bad(", "bad.cpp");
  const auto empty = find_cpp_views("int helper() { return 4; }", "empty.cpp");
  return first.function == "screen" && second.function == "screen" && third.function == "details" &&
      first.offset == first_offset && second.offset == second_offset &&
      third.offset == source.find("plainroot_ui_widget* details") &&
      first.view.design.nodes.front().label == "Main" && second.view.design.nodes.front().label == "Alternative" &&
      third.view.report.path == "views.cpp" && chosen.view &&
      import_bundle(third.view) == import_bundle(*chosen.view) &&
      import_cpp_view(source, "views.cpp", "screen").error == CppImportError::ambiguous_view &&
      malformed.views.empty() && malformed.error == CppImportError::invalid_source &&
      empty.views.empty() && empty.error == CppImportError::no_view;
}

}  // namespace

int main() {
  if (!finds_cpp_views()) {
    std::cerr << "C++ discovery must preserve each recoverable view and its source location\n";
    return 1;
  }
  Document design{{
      {1, Kind::label, "Appearance", {}, {}, false},
      {2, Kind::text_field, "Display name", "Plainroot \\", {}, false},
      {3, Kind::toggle, "Dark theme", {}, {}, true},
      {4, Kind::button, "Apply \"theme\"", {}, "form.apply", false},
      {5, Kind::markdown, "Help", "## Description\n\tSample", {}, false},
  }, 6};
  const auto check = [](bool result, std::string_view message) {
    if (!result) std::cerr << message << '\n';
    return result;
  };
  const auto encoded = encode_document(design);
  if (!check(encoded && decode_document(*encoded) == design,
             "Expected the native design to reopen with its stable IDs and values"))
    return 1;
  Document structure{{
      {1, Kind::disclosure, "Details", {}, {}, false},
      {2, Kind::button, "Reset", {}, "reset", false, 1},
      {3, Kind::slot, "Content", "document_content", {}, false, 1},
      {4, Kind::label, "Footer", {}, {}, false},
  }, 5};
  structure.nodes.front().header_action = 2;
  const auto copies = duplicate_subtree(structure, 1);
  if (!check(copies.size() == 3 && structure.nodes[1].id == copies.at(1) &&
                 find_node(structure, copies.at(1))->header_action == copies.at(2) &&
                 find_node(structure, copies.at(2))->parent == copies.at(1) &&
                 find_node(structure, copies.at(3))->value != "document_content",
             "Duplication must preserve order and remap private references and slots")) return 1;
  const auto before_invalid_wrap = structure;
  if (!check(!wrap_in_column(structure, 2, "Column") && structure == before_invalid_wrap,
             "Wrapping a disclosure header action must preserve the original on rejection")) return 1;
  auto footer = std::ranges::find(structure.nodes, 4, &Node::id);
  footer->flex = 2;
  const auto wrapper = wrap_in_column(structure, 4, "Column");
  if (!check(wrapper && find_node(structure, 4)->parent == *wrapper &&
                 find_node(structure, 4)->flex == 0 && find_node(structure, *wrapper)->flex == 2,
             "Wrapping must preserve the child's ID and transfer its outer flex")) return 1;
  Document dense;
  for (NodeId id = 1; id <= 32; ++id) {
    dense.nodes.push_back({id, Kind::list_box, "Options", {}, {}, false});
    for (int option = 0; option < 64; ++option)
      dense.nodes.back().selection.options.push_back({option, std::string(64, 'x')});
  }
  dense.next_id = 33;
  const auto dense_bytes = encode_document(dense);
  if (!check(dense_bytes && dense_bytes->size() <= maximum_document_bytes &&
                 decode_document(*dense_bytes) == dense && !dense_bytes->contains("\n  \"nodes\""),
             "Large valid designs must save and reopen using compact JSON")) return 1;
  ApplicationDesign dense_project{"org.plainroot.dense", "Dense", "1", {}, "main", {
      {"main", "Main", ViewRole::page, dense, {}, {}},
  }, {}};
  const auto dense_project_bytes = encode_application(dense_project);
  const auto dense_project_reopened = dense_project_bytes ? decode_application(*dense_project_bytes) : std::nullopt;
  if (!check(dense_project_reopened && encode_application(*dense_project_reopened) == dense_project_bytes,
             "Large application projects must save and reopen")) return 1;
  auto oversized = dense;
  for (auto& node : oversized.nodes)
    for (auto& option : node.selection.options) option.label = std::string(150, 'x');
  History size_history;
  if (!check(valid_document(oversized) && !encode_document(oversized) &&
                 !size_history.commit(oversized),
             "Edits that cannot be saved must be rejected")) return 1;
  const auto a = generate_views(design);
  const auto b = generate_views(*decode_document(*encoded));
  if (!check(a && b && a->cpp == b->cpp && a->lua == b->lua &&
                 a->cpp_ranges == b->cpp_ranges && a->lua_ranges == b->lua_ranges && maps_every_widget(design) &&
                 a->cpp.contains("markdown_5") && a->lua.contains("markdown_5") &&
                 a->cpp.contains("Apply \\\"theme\\\"") && a->lua.contains("Apply \\\"theme\\\""),
             "Expected deterministic, escaped output and a matching Markdown slot"))
    return 1;
  if (!check(!decode_document("{\"version\":2,\"next_id\":1,\"nodes\":[]}") &&
                 !decode_document("{\"version\":1,\"next_id\":2147483648,\"nodes\":[]}") &&
                 !decode_document(std::string(maximum_document_bytes + 1, ' ')),
             "Expected unsupported revisions, IDs, and oversized input to be rejected"))
    return 1;
  auto invalid = design;
  invalid.nodes[1].id = invalid.nodes[0].id;
  if (!check(!encode_document(invalid) && !generate_views(invalid),
             "Expected duplicate node IDs to be rejected"))
    return 1;
  auto styled = design;
  styled.nodes[0].appearance = "display_medium";
  styled.nodes[3].appearance = "tonal";
  const auto styled_bytes = encode_document(styled);
  if (!check(styled_bytes && decode_document(*styled_bytes) == styled,
             "Label typography and button style must round-trip")) return 1;
  auto wrong_property = *styled_bytes;
  wrong_property.replace(wrong_property.find("typography"), std::string_view("typography").size(), "style");
  auto wrong_token = *styled_bytes;
  wrong_token.replace(wrong_token.find("display_medium"), std::string_view("display_medium").size(), "filled");
  if (!check(!decode_document(wrong_property) && !decode_document(wrong_token),
             "Reject appearance properties and tokens for other component kinds")) return 1;
  Document button_options{{{1, Kind::button_group, "View mode", {}, {}, false}}, 2};
  auto& group = button_options.nodes.front();
  group.selection = {{{1, "List", "menu"}, {2, "Details"}}, 1};
  const auto group_bytes = encode_document(button_options);
  if (!check(group_bytes && decode_document(*group_bytes) == button_options,
             "Button-group options must reopen with bundled icons and text-only options")) return 1;
  group.kind = Kind::radio_group;
  if (!check(!encode_document(button_options), "Radio groups reject option icons")) return 1;
  group.kind = Kind::button_group;
  group.selection.options.front().icon = "external-image";
  if (!check(!encode_document(button_options), "Button groups reject unknown icon names")) return 1;

  Document navigation{{{1, Kind::navigation_drawer, "Main navigation", {}, {}, false}}, 2};
  auto& drawer = navigation.nodes.front();
  drawer.selection = {{{9, "Settings", "settings", "settings"}, {3, "Home", "home", "workspace"}}, 3, true};
  const auto navigation_bytes = encode_document(navigation);
  if (!check(navigation_bytes && decode_document(*navigation_bytes) == navigation,
      "Drawer preserves ordered destinations, route IDs, icons, and compact presentation")) return 1;
  drawer.selection.options[0].route = "workspace";
  if (!check(!encode_document(navigation), "Drawer rejects duplicate routes")) return 1;
  drawer.selection.options[0].route = "9-invalid";
  if (!check(!encode_document(navigation), "Drawer rejects malformed route IDs")) return 1;
  drawer.selection.options[0].route = "settings";
  ApplicationDesign navigation_project{"org.plainroot.drawer", "Navigation", "1", {}, "workspace", {
      {"workspace", "Workspace", ViewRole::page, navigation, {}, {}},
      {"settings", "Settings", ViewRole::page, {}, {}, {}},
  }, {}};
  if (!check(generate_application(navigation_project).has_value(), "Drawer targets existing application pages"))
    return 1;
  navigation_project.views.back().role = ViewRole::dialog;
  if (!check(!generate_application(navigation_project), "Drawer cannot target an application dialog")) return 1;
  navigation_project.views.pop_back();
  if (!check(!generate_application(navigation_project), "Drawer cannot target a missing application page")) return 1;

  Document menu{{
      {1, Kind::app_bar, "Workspace", {}, {}, false},
      {2, Kind::app_bar_action, "Back", {}, "route.back", false, 1},
      {3, Kind::app_bar_action, "Save", {}, "project.save", false, 1},
      {4, Kind::menu_button, "More", {}, {}, false, 1},
      {5, Kind::submenu, "Export", {}, {}, false, 4},
      {6, Kind::submenu, "Formats", {}, {}, false, 5},
      {7, Kind::menu_item, "Lua", {}, "export.lua", false, 6},
  }, 8};
  menu.nodes[0].header_action = 2;
  menu.nodes[1].icon = "arrow_back";
  menu.nodes[2].icon = "check";
  menu.nodes[3].icon = "more";
  const auto menu_bytes = encode_document(menu);
  if (!check(menu_bytes && decode_document(*menu_bytes) == menu && menu_has_commands(menu, 4),
             "App bar and nested action menus round-trip")) return 1;
  if (!check(maps_every_widget(menu), "Source ranges include nested menu entries and app-bar actions")) return 1;
  auto invalid_menu = menu;
  invalid_menu.nodes[0].header_action = 0;
  if (!check(!encode_document(invalid_menu), "App bar allows at most two trailing actions")) return 1;
  invalid_menu = menu;
  invalid_menu.nodes[3].icon.clear();
  if (!check(!encode_document(invalid_menu), "App bar overflow requires a bundled icon")) return 1;
  invalid_menu = menu;
  invalid_menu.nodes[6].kind = Kind::submenu;
  invalid_menu.nodes[6].action.clear();
  if (!check(!encode_document(invalid_menu) && !move_node(menu, 7, 0, 0),
             "Menu entries stay in scope and submenus stop at three levels")) return 1;

  Document split_buttons{{{1, Kind::split_button, "Publish", {}, "route.preview", false}}, 2};
  auto& split = split_buttons.nodes.front();
  split.secondary_action = "dialog.options";
  split.appearance = "tonal";
  split.flex = 1;
  const auto split_bytes = encode_document(split_buttons);
  if (!check(split_bytes && decode_document(*split_bytes) == split_buttons,
             "Split buttons must preserve both action IDs, flex and style")) return 1;
  split.secondary_action = split.action;
  if (!check(!encode_document(split_buttons), "Split buttons reject duplicate actions")) return 1;
  split.secondary_action.clear();
  if (!check(!encode_document(split_buttons), "Split buttons require a secondary action")) return 1;
  split.secondary_action = "dialog.options";
  ApplicationDesign split_project{"org.plainroot.split", "Publishing", "1", {}, "workspace", {
      {"workspace", "Workspace", ViewRole::page, split_buttons, {}, {}},
      {"preview", "Preview", ViewRole::page, {}, {}, {}},
      {"options", "Options", ViewRole::dialog, {}, {}, {}},
  }, {}};
  if (!check(generate_application(split_project).has_value(),
             "The two split actions can dispatch a page route and a dialog independently")) return 1;
  split_project.views.pop_back();
  if (!check(!generate_application(split_project), "Missing secondary dialog rejects an application export")) return 1;

  Document forms{{{1, Kind::form_field, "Notes", {}, {}, false},
                  {2, Kind::text_area, "Notes input", {}, {}, false, 1}}, 3};
  forms.nodes.front().form_description = "Explain what happened.";
  forms.nodes.front().required_message = "Enter your notes.";
  forms.nodes.front().form_spacing = 10;
  const auto form_bytes = encode_document(forms);
  if (!check(form_bytes && decode_document(*form_bytes) == forms && !move_node(forms, 2, 0, 0),
             "Form fields preserve their typed input and reject removing it via reparenting")) return 1;
  forms.nodes.back().kind = Kind::checkbox;
  if (!check(!encode_document(forms), "Form fields reject non-text children")) return 1;
  forms.nodes.pop_back();
  if (!check(!encode_document(forms), "Form fields require exactly one input")) return 1;

  Document paging{{{1, Kind::pagination, "Results", {}, {}, false},
                   {2, Kind::carousel, "Highlights", {}, {}, false},
                   {3, Kind::label, "First", {}, {}, false, 2},
                   {4, Kind::label, "Second", {}, {}, false, 2}}, 5};
  for (auto& node : paging.nodes) {
    if (!is_paged_widget(node.kind)) continue;
    node.previous_label = "Previous";
    node.next_label = "Next";
  }
  paging.nodes[0].page_count = UINT32_MAX;
  paging.nodes[0].page_index = UINT32_MAX - 1;
  paging.nodes[1].initial_page = 4;
  const auto pages = encode_document(paging);
  if (!check(pages && decode_document(*pages) == paging && move_node(paging, 4, 2, 3) &&
        initial_page_index(paging, paging.nodes[1]) == 0,
      "Pagination preserves unsigned bounds and carousel selection follows the stable slide ID")) return 1;
  paging.nodes[1].page_key = page_binding(paging.nodes[0]);
  if (!check(!encode_document(paging), "Page controls reject duplicate binding IDs")) return 1;
  paging.nodes[1].page_key.clear();
  paging.nodes[0].page_count = 0;
  if (!check(!encode_document(paging), "Empty pagination only allows index zero")) return 1;

  Document chips{{{1, Kind::filter_chip, "Open now", {}, {}, true},
                   {2, Kind::input_chip, "Member", {}, "member.remove", false}}, 3};
  chips.nodes[0].hide_selection_indicator = true;
  const auto chip_bytes = encode_document(chips);
  if (!check(chip_bytes && decode_document(*chip_bytes) == chips,
      "Filter state and input-chip removal action must round-trip")) return 1;
  chips.nodes[1].checked = true;
  if (!check(!encode_document(chips), "Input chips reject filter state")) return 1;
  chips.nodes[1].checked = false;
  chips.nodes[1].hide_selection_indicator = true;
  if (!check(!encode_document(chips), "Only filter chips accept a selection indicator")) return 1;
  chips.nodes[1].hide_selection_indicator = false;
  chips.nodes[1].action.clear();
  if (!check(!encode_document(chips), "Input chips require an action for removal requests")) return 1;

  Document card_form{{
      {1, Kind::card, "Options", {}, {}, false},
      {2, Kind::checkbox, "Share draft", {}, {}, true, 1},
  }, 3};
  auto& card = card_form.nodes.front();
  card.appearance = "outlined";
  card.flex = 2;
  const auto card_bytes = encode_document(card_form);
  if (!check(card_bytes && decode_document(*card_bytes) == card_form &&
                 !move_node(card_form, 1, 2, 0),
             "Card variant, child order, flex and checked defaults must round-trip")) return 1;
  card.appearance = "tonal";
  if (!check(!encode_document(card_form) && !generate_views(card_form),
             "Reject button-only variants in a card")) return 1;
  card.appearance = "elevated";
  card.flex = maximum_flex_weight + 1;
  if (!check(!encode_document(card_form), "Reject a card flex weight outside its bounds")) return 1;
  card.flex = 0;
  card.checked = true;
  if (!check(!encode_document(card_form), "Reject a checked state outside a boolean control")) return 1;
  Document feedback{{
      {1, Kind::callout, "Results", {}, {}, false},
      {2, Kind::paragraph, "Message", "Review the changes.", {}, false, 1},
      {3, Kind::divider, "Separator", {}, {}, false},
  }, 4};
  feedback.nodes[0].appearance = "warning";
  feedback.nodes[2].appearance = "vertical";
  const auto feedback_bytes = encode_document(feedback);
  if (!check(feedback_bytes && decode_document(*feedback_bytes) == feedback &&
                 !move_node(feedback, 2, 3, 0),
             "Callout children and divider orientation must round-trip")) return 1;
  feedback.nodes[2].appearance = "warning";
  if (!check(!generate_views(feedback), "A divider rejects callout tones")) return 1;
  feedback.nodes[2].appearance = "horizontal";
  feedback.nodes[0].appearance = "purple";
  if (!check(!generate_views(feedback), "A callout rejects arbitrary tones")) return 1;
  Document scroll{{
      {1, Kind::scroll_area, "Canvas", {}, {}, false},
      {2, Kind::label, "Content", {}, {}, false, 1},
  }, 3};
  auto& area = scroll.nodes.front();
  area.viewport_width = 220;
  area.viewport_height = 144;
  area.content_width = 1800;
  if (!check(!encode_document(scroll), "A fixed scroll extent requires both dimensions")) return 1;
  area.content_height = 1400;
  const auto scroll_bytes = encode_document(scroll);
  if (!check(scroll_bytes && decode_document(*scroll_bytes) == scroll,
             "The viewport and fixed extent reopen with their authored dimensions")) return 1;
  area.content_height = maximum_scroll_extent + 1;
  if (!check(!generate_views(scroll), "Reject fixed content beyond the authored range")) return 1;
  area.content_height = 1400;
  area.kind = Kind::horizontal_scroll;
  if (!check(!generate_views(scroll), "Horizontal-only areas reject a fixed two-axis extent")) return 1;
  Document composition{{
      {1, Kind::alignment, "Alignment", {}, {}, false},
      {2, Kind::label, "Caption", {}, {}, false, 1},
      {3, Kind::centered_row, "Header", {}, {}, false},
      {4, Kind::label, "Start", {}, {}, false, 3},
      {5, Kind::label, "Center", {}, {}, false, 3},
      {6, Kind::label, "End", {}, {}, false, 3},
      {7, Kind::adaptive_box, "Adaptive box", {}, {}, false},
  }, 8};
  composition.nodes[0].horizontal_alignment = "end";
  composition.nodes[0].vertical_alignment = "stretch";
  composition.nodes[6].compact_axis = "horizontal";
  const auto composition_bytes = encode_document(composition);
  if (!check(composition_bytes && decode_document(*composition_bytes) == composition &&
                 !move_node(composition, 2, 3, 0) && !move_node(composition, 4, 1, 0),
             "Layout choices round-trip and each child limit applies before a move")) return 1;
  composition.nodes[0].horizontal_alignment = "left";
  if (!check(!generate_views(composition), "Reject physical alignment values")) return 1;
  composition.nodes[0].horizontal_alignment = "end";
  composition.nodes[6].expanded_axis = "diagonal";
  if (!check(!generate_views(composition), "Reject unknown adaptive axes")) return 1;
  Document list{{{1, Kind::list, "Tasks", {}, {}, false},
                 {2, Kind::list_item, "Row", {}, {}, false, 1},
                 {3, Kind::checkbox, "Completed", {}, {}, false, 2}}, 4};
  list.nodes[1].appearance = "two_line";
  const auto list_bytes = encode_document(list);
  if (!check(list_bytes && decode_document(*list_bytes) == list &&
                !move_node(list, 2, 0, 0) && !move_node(list, 3, 1, 0),
             "List items require a list parent, and list children must be list items")) return 1;
  list.nodes[1].appearance = "four_line";
  if (!check(!encode_document(list), "Reject unsupported list item variants")) return 1;
  Document table{{{1, Kind::table, "Files", {}, {}, false}}, 2};
  table.nodes[0].table = {"files", {{"name", "File", 2, "Preview file"}, {"state", "Status", 0}}, "u64"};
  const auto table_bytes = encode_document(table);
  if (!check(table_bytes && decode_document(*table_bytes) == table,
             "Table collection metadata and preview data round-trip")) return 1;
  table.nodes[0].table.columns.front().width_weight = 0;
  if (!check(!generate_views(table), "A table needs positive total column weight")) return 1;
  table.nodes[0].table.columns.front().width_weight = 2;
  table.nodes[0].table.columns.back().field = "name";
  if (!check(!generate_views(table), "Reject duplicate table projection fields")) return 1;
  Document repeat{{{1, Kind::repeat, "Tasks", {}, {}, false},
                   {2, Kind::row, "Row", {}, {}, false, 1},
                   {3, Kind::label, "Sample", {}, {}, false, 2},
                   {4, Kind::row_selection, "Select", {}, "items.select", false, 2}}, 5};
  repeat.nodes.front().repeat = {"tasks", "text"};
  repeat.nodes[2].model_field = "name";
  repeat.nodes.back().model_field = "selected";
  const auto repeat_bytes = encode_document(repeat);
  if (!check(repeat_bytes && decode_document(*repeat_bytes) == repeat &&
             !move_node(repeat, 4, 0, 0), "Repeat bindings require a compatible template parent")) return 1;
  if (!check(maps_every_widget(repeat), "Source ranges include indented repeat template nodes in both targets"))
    return 1;
  repeat.nodes.back().model_field = "name";
  if (!check(!generate_views(repeat), "Reject contradictory repeat field types")) return 1;
  Document tabs{{
      {1, Kind::tabs, "Document tabs", {}, {}, false},
      {2, Kind::tab_page, "First", {}, {}, false, 1},
      {3, Kind::tab_page, "Second", {}, {}, false, 1},
      {4, Kind::label, "Body", {}, {}, false, 2},
      {5, Kind::tabs, "Other tabs", {}, {}, false},
  }, 6};
  tabs.nodes.front().initial_page = 3;
  const auto tabs_bytes = encode_document(tabs);
  if (!check(tabs_bytes && decode_document(*tabs_bytes) == tabs &&
                 !move_node(tabs, 4, 1, 0) && !move_node(tabs, 2, 0, 0) &&
                 move_node(tabs, 3, 1, 2) &&
                 find_node(tabs, 1)->initial_page == 3 && initial_page_index(tabs, *find_node(tabs, 1)) == 0 &&
                 move_node(tabs, 3, 5, 0) && find_node(tabs, 1)->initial_page == 0,
             "Tab pages have typed parents and keep a stable initial page through reorder")) return 1;
  ApplicationDesign tabs_project{};
  tabs_project.views = {
      {"workspace", "Workspace", ViewRole::page, {}, {{9, "workbench", 0, 0, {}}}, {}},
      {"workbench", "Workbench", ViewRole::partial, *decode_document(*tabs_bytes), {}, {}},
  };
  const auto expanded = expand_view(tabs_project, tabs_project.views.front());
  if (!check(expanded && expanded->nodes.size() == 6 && expanded->nodes[1].initial_page != 3 &&
                initial_page_index(*expanded, expanded->nodes[1]) == 1,
             "A partial instance remaps its selected tab to the cloned page")) return 1;
  auto destination = std::ranges::find(tabs.nodes, 5, &Node::id);
  destination->initial_page = 3;
  remove_subtree(tabs, 3);
  if (!check(valid_document(tabs) && find_node(tabs, 5)->initial_page == 0,
             "Deleting a selected tab resets the authored initial page")) return 1;
  Document switchers{{{1, Kind::view_switcher, "Pages", {}, {}, false},
                      {2, Kind::view_switcher, "Status pages", {}, {}, false}}, 3};
  switchers.nodes[0].page_key = "page_2";
  if (!check(!encode_document(switchers), "An explicit binding cannot shadow an automatic page binding"))
    return 1;
  switchers.nodes[0].page_key = "workspace";
  switchers.nodes[0].page_transition = "crossfade";
  const auto switches = encode_document(switchers);
  if (!check(switches && decode_document(*switches) == switchers,
             "Named page binding and transition round-trip")) return 1;
  ApplicationDesign page_project{};
  page_project.views = {
      {"workspace", "Workspace", ViewRole::page, {}, {{9, "panel", 0, 0, {}}, {10, "panel", 0, 0, {}}}, {}},
      {"panel", "Panel", ViewRole::partial, switchers, {}, {}},
  };
  if (!check(!expand_view(page_project, page_project.views.front()),
             "Two partial instances cannot share an explicit page binding")) return 1;
  page_project.views.back().document.nodes.front().page_key.clear();
  if (!check(expand_view(page_project, page_project.views.front()).has_value(),
             "Two partial instances receive independent automatic page bindings")) return 1;
  Document disclosure{{
      {1, Kind::disclosure, "Advanced", {}, {}, false},
      {2, Kind::label, "Body", {}, {}, false, 1},
      {3, Kind::button, "Reset", {}, "draft.reset", false, 1},
  }, 4};
  disclosure.nodes.front().expanded = true;
  disclosure.nodes.front().header_action = 2;
  if (!check(!encode_document(disclosure), "Disclosure header actions must be direct button children")) return 1;
  disclosure.nodes.front().header_action = 3;
  disclosure.nodes.front().flex = 2;
  const auto disclosure_bytes = encode_document(disclosure);
  ApplicationDesign disclosure_project{};
  disclosure_project.views = {
      {"workspace", "Workspace", ViewRole::page, {}, {{9, "panel", 0, 0, {}}}, {}},
      {"panel", "Panel", ViewRole::partial, disclosure, {}, {}},
  };
  const auto cloned_disclosure = expand_view(disclosure_project, disclosure_project.views.front());
  const auto* cloned_header = cloned_disclosure && cloned_disclosure->nodes.size() == 4
      ? find_node(*cloned_disclosure, cloned_disclosure->nodes[1].header_action) : nullptr;
  if (!check(disclosure_bytes && decode_document(*disclosure_bytes) == disclosure &&
                 cloned_header && cloned_header->kind == Kind::button && cloned_header->id != 3 &&
                 move_node(disclosure, 3, 1, 2) && find_node(disclosure, 1)->header_action == 3 &&
                 move_node(disclosure, 3, 0, 0) && find_node(disclosure, 1)->header_action == 0,
             "Disclosure header actions survive reorder and clone, then clear on reparent")) return 1;
  auto removed_action = *decode_document(*disclosure_bytes);
  remove_subtree(removed_action, 3);
  if (!check(valid_document(removed_action) && find_node(removed_action, 1)->header_action == 0,
             "Deleting the header button clears its reference")) return 1;
  History history;
  if (!check(history.commit(design) && history.undo() &&
                 history.document().nodes.empty() && history.document().next_id == 6 &&
                 history.redo() && history.document() == design && !history.redo(),
             "Expected undo and redo to retain the next stable identifier"))
    return 1;

  const auto legacy = decode_document(R"json({"version":1,"next_id":4,"nodes":[
    {"id":2,"kind":"markdown","label":"Help","value":"Sample","action":"","checked":false},
    {"id":3,"kind":"button","label":"Apply","value":"","action":"form.apply","checked":false}
  ]})json");
  const auto migrated = legacy ? encode_document(*legacy) : std::nullopt;
  const auto migrated_sources = legacy ? generate_views(*legacy) : std::nullopt;
  if (!check(legacy && migrated && decode_document(*migrated) == legacy &&
                 legacy->nodes.front().id == 2 && legacy->nodes.back().id == 3 &&
                 migrated_sources && migrated_sources->cpp.contains("markdown_2") &&
                 migrated_sources->lua.contains("Designer widget 3") &&
                 migrated_sources->lua.contains("form.apply"),
             "Legacy order, IDs, actions and message contexts must survive migration"))
    return 1;

  auto tree = design;
  tree.nodes.push_back({6, Kind::column, "Group", {}, {}, false});
  tree.nodes.push_back({7, Kind::padding, "Inset", {}, {}, false, 6});
  tree.next_id = 8;
  if (!check(move_node(tree, 1, 7, 0) && children_of(tree, 7).front()->id == 1 &&
                 !move_node(tree, 2, 7, 0) && !move_node(tree, 6, 7, 0) && !move_node(tree, 3, 2, 0),
             "Nested moves must validate child counts, leaf parents and cycles"))
    return 1;
  const auto nested = encode_document(tree);
  if (!check(nested && decode_document(*nested) == tree && history.commit(tree),
             "The nested tree must round-trip with its layout properties"))
    return 1;
  remove_subtree(tree, 6);
  if (!check(!find_node(tree, 6) && !find_node(tree, 7) && !find_node(tree, 1) &&
                 find_node(tree, 2) && history.commit(tree) && history.undo() &&
                 find_node(history.document(), 1),
             "Deleting a whole subtree must be one undoable change"))
    return 1;

  Document content{{{1, Kind::paragraph, "Overview", "Two\nlines", {}, false},
                    {2, Kind::text_area, "Notes", "é\nx", {}, false}}, 3};
  auto& field = content.nodes[1];
  field.visible_lines = 4;
  field.max_bytes = 4;
  field.placeholder = "Add notes";
  const auto content_bytes = encode_document(content);
  if (!check(content_bytes && decode_document(*content_bytes) == content,
             "Multiline content and bounds must round-trip"))
    return 1;
  for (const std::string_view invalid : {"A\tB", "A\x7f" "B", "A\xc2\x85" "B", "A\xe2\x80\xa8" "B"}) {
    auto unsupported = content;
    unsupported.nodes[0].value = invalid;
    if (!check(!encode_document(unsupported), "Reject paragraph controls the renderer cannot display"))
      return 1;
  }
  field.max_bytes = 3;
  if (!check(!encode_document(content), "Initial text must fit the authored UTF-8 byte limit"))
    return 1;
  field.max_bytes = 4;
  field.visible_lines = 101;
  if (!check(!encode_document(content), "Text area line count must stay within the shared range"))
    return 1;
  field.visible_lines = 4;
  field.placeholder = "Add\nnotes";
  if (!check(!encode_document(content), "Placeholder text must be a single line")) return 1;

  Document field_variants{{
      {1, Kind::search_field, "Find files", "draft", "workspace.find", false},
      {2, Kind::password_field, "Access code", {}, "workspace.unlock", false},
  }, 3};
  field_variants.nodes[0].placeholder = "Search by name";
  field_variants.nodes[0].max_bytes = 5;
  const auto variants_bytes = encode_document(field_variants);
  if (!check(variants_bytes && decode_document(*variants_bytes) == field_variants,
             "Search and password settings must round-trip")) return 1;
  field_variants.nodes[1].value = "synthetic";
  if (!check(!encode_document(field_variants), "Password designs reject initial text")) return 1;
  field_variants.nodes[1].value.clear();
  field_variants.nodes[0].max_bytes = 4;
  if (!check(!encode_document(field_variants), "Search initial text must fit its byte limit")) return 1;

  Document choices{{{1, Kind::dropdown, "Project source", {}, {}, false}}, 2};
  auto& dropdown = choices.nodes.front().selection;
  dropdown = {{{7, "Local"}, {-2147483647 - 1, "Remote"}, {2147483647, "Sample"}}, 7};
  const auto choice_bytes = encode_document(choices);
  if (!check(choice_bytes && decode_document(*choice_bytes) == choices,
             "Dropdown options preserve authored order and the signed integer range")) return 1;
  auto overflow = *choice_bytes;
  constexpr std::string_view largest = "2147483647";
  const auto position = overflow.find(largest);
  if (position == std::string::npos) return 1;
  overflow.replace(position, largest.size(), "18446744073709551615");
  if (!check(!decode_document(overflow), "Dropdown options reject unsigned overflow")) return 1;
  dropdown.initial = 12;
  if (!check(!encode_document(choices), "A dropdown needs an initial value present in its options")) return 1;
  dropdown.initial = 7;
  dropdown.options.back().value = 7;
  if (!check(!encode_document(choices), "Dropdown option values must be unique")) return 1;
  dropdown.options.clear();
  for (std::int32_t value = 1; value <= static_cast<std::int32_t>(maximum_selection_options); ++value)
    dropdown.options.push_back({value, std::string(maximum_label_bytes, 'a')});
  Document oversized_choices;
  for (NodeId id = 1; id <= static_cast<NodeId>(maximum_nodes); ++id) {
    oversized_choices.nodes.push_back(choices.nodes.front());
    oversized_choices.nodes.back().id = id;
  }
  oversized_choices.next_id = static_cast<NodeId>(maximum_nodes) + 1;
  return check(valid_document(oversized_choices) && !encode_document(oversized_choices),
               "The saved design must fit its byte limit before it can be written") ? 0 : 1;
}
