#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <plainroot/ui/content.h>
#include <unicode/unistr.h>

#include <algorithm>

namespace plainroot::designer {
namespace {

icu::UnicodeString folded(std::string_view text) {
  return icu::UnicodeString::fromUTF8(icu::StringPiece(text.data(), text_length(text))).foldCase();
}

plainroot_ui_widget* attach_panel(plainroot_ui_context* context, plainroot_ui_widget* parent,
                                 plainroot_ui_widget*& panel, std::string_view name) {
  panel = plainroot_ui_vertical_scroll_area_create_v1(context, 304, 0, 0);
  auto* padding = plainroot_ui_padding_create_v1(context, 12, 12, 12, 12, 0);
  auto* column = plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  if (!add_child(parent, panel) || !name_widget(panel, name) || !add_child(panel, padding) ||
      !add_child(padding, column))
    return nullptr;
  (void)plainroot_ui_widget_set_corner_radius_v1(panel, 12);
  (void)plainroot_ui_widget_set_surface_color_role_v1(panel, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_LOW_V3);
  return column;
}

}  // namespace

DesignerUi::DesignerUi(plainroot_ui_context* context, std::uint32_t text_direction, const char* language)
    : context_(context), text_direction_(text_direction), preview_(language) {}

plainroot_ui_widget* DesignerUi::button(Command command, std::string_view caption, std::uint32_t style) {
  const auto index = static_cast<std::size_t>(command);
  actions_[index] = {this, command};
  auto widget = own_widget(plainroot_ui_button_create_v1(
      context_, caption.data(), text_length(caption), 1.0F, activated, &actions_[index]));
  if (plainroot_ui_button_set_style_v1(widget.get(), style) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  buttons_[index] = widget.get();
  return widget.release();
}

plainroot_ui_widget* DesignerUi::icon_button(Command command, std::uint32_t icon,
                                           std::string_view name) {
  const auto index = static_cast<std::size_t>(command);
  actions_[index] = {this, command};
  auto widget = own_widget(plainroot_ui_icon_button_create_v1(
      context_, icon, name.data(), text_length(name), 0, activated, &actions_[index]));
  if (plainroot_ui_widget_set_tooltip_v1(widget.get(), name.data(), text_length(name)) !=
      PLAINROOT_UI_RESULT_OK)
    return nullptr;
  buttons_[index] = widget.get();
  return widget.release();
}

bool DesignerUi::add_property(plainroot_ui_widget* parent, Property& property,
                              std::string_view caption, std::uint32_t maximum, bool multiline) {
  auto group = own_widget(plainroot_ui_form_field_create_v1(context_, caption.data(),
      text_length(caption), nullptr, 0, 4.0F, 0.0F));
  auto* input = multiline
      ? plainroot_ui_text_area_create_v1(context_, "", 0, "", 0, maximum, 4, 0.0F, nullptr, nullptr)
      : plainroot_ui_text_field_create_v1(context_, "", 0, "", 0, maximum, 0.0F, nullptr, nullptr);
  if (!add_child(group.get(), input) || !name_widget(input, caption)) return false;
  property = {group.get(), input};
  return add_child(parent, group.release());
}

bool DesignerUi::build() {
  constexpr std::string_view styles = R"css(
.app-menu { color: var(--plainroot-color-on-surface); }
.preview-page { border-color: var(--plainroot-color-outline-variant); border-width: 1px; }
.widget-outline { border-color: var(--plainroot-color-outline); border-width: 1px; }
.widget-selected { border-color: var(--plainroot-color-primary); border-width: 1px; }
.drop-target { border-color: var(--plainroot-color-primary); border-width: 2px; }
.side-sheet { border-color: var(--plainroot-color-outline-variant); border-width: 1px; }
.floating-actions { padding: 0px; }
.sheet-toolbar-clearance { padding: 4px 16px 80px; }
)css";
  if (plainroot_ui_context_set_stylesheet_v1(context_, styles.data(), styles.size()) !=
      PLAINROOT_UI_RESULT_OK)
    return false;
  auto root = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F));
  if (!build_app_bar(root.get())) return false;

  auto* body = plainroot_ui_padding_create_v1(context_, 12, 12, 12, 12, 1);
  auto* main = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  if (!add_child(root.get(), body) || !add_child(body, main))
    return false;

  work_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, 12, 1);
  project_bar_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, 8, 0);
  project_picker_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  auto* application_settings = button(Command::application_settings, _("Application settings"));
  empty_state_ = plainroot_ui_alignment_create_v1(context_, PLAINROOT_UI_ALIGN_CENTER,
                                                  PLAINROOT_UI_ALIGN_CENTER, 1);
  if (!add_child(main, project_bar_) || !add_child(project_bar_, project_picker_host_) ||
      !add_child(project_bar_, application_settings) ||
      plainroot_ui_widget_set_flex_v1(application_settings, 0) != PLAINROOT_UI_RESULT_OK ||
      !add_child(main, work_) || !build_start_panel(work_) || !build_workspace(work_) ||
      !add_child(main, empty_state_) || !add_child(empty_state_, label(context_, _("No design open."))))
    return false;
  auto* footer = plainroot_ui_padding_create_v1(context_, 16, 4, 16, 4, 0);
  status_text_ = _("New design");
  status_ = label(context_, status_text_, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  if (!add_child(root.get(), footer) || !add_child(footer, status_) || !refresh()) return false;
  (void)plainroot_ui_widget_set_surface_color_role_v1(footer, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_LOW_V3);
  if (plainroot_ui_context_set_root_v1(context_, root.get()) != PLAINROOT_UI_RESULT_OK) return false;
  (void)root.release();
  return true;
}

bool DesignerUi::build_start_panel(plainroot_ui_widget* parent) {
  auto* column = attach_panel(context_, parent, start_panel_, _("Widget panel"));
  if (!column) return false;
  palette_scroll_ = plainroot_ui_vertical_scroll_area_create_v1(context_, 260, 196, 0);
  auto* palette = plainroot_ui_wrap_create_v1(context_, 4, 4, 0);
  const std::string_view search = _("Search widgets");
  palette_search_ = plainroot_ui_search_field_create_v1(context_, "", 0, search.data(),
      text_length(search), maximum_label_bytes, 0, palette_changed, this);
  palette_empty_ = label(context_, _("No matching widgets."));
  insertion_hint_ = label(context_, "", PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  if (!add_child(column, palette_search_) || !name_widget(palette_search_, search) ||
      !add_child(column, insertion_hint_) || !add_child(column, palette_scroll_) ||
      !name_widget(palette_scroll_, _("Widget palette")) ||
      !add_child(palette_scroll_, palette) ||
      !build_palette_button(palette, Command::add_label, _("Label")) ||
      !build_palette_button(palette, Command::add_paragraph, _("Paragraph")) ||
      !build_palette_button(palette, Command::add_link, _("Link")) ||
      !build_palette_button(palette, Command::add_rich_text, _("Rich text")) ||
      !build_palette_button(palette, Command::add_image, _("Image")) ||
      !build_palette_button(palette, Command::add_icon, _("Icon")) ||
      !build_palette_button(palette, Command::add_code_block, _("Code block")) ||
      !build_palette_button(palette, Command::add_field, _("Text field")) ||
      !build_palette_button(palette, Command::add_form_field, _("Form field")) ||
      !build_palette_button(palette, Command::add_text_area, _("Text area")) ||
      !build_palette_button(palette, Command::add_search_field, _("Search field")) ||
      !build_palette_button(palette, Command::add_password_field, _("Password field")) ||
      !build_palette_button(palette, Command::add_dropdown, _("Dropdown")) ||
      !build_palette_button(palette, Command::add_date_picker, _("Date picker")) ||
      !build_palette_button(palette, Command::add_time_picker, _("Time picker")) ||
      !build_palette_button(palette, Command::add_radio_group, _("Radio group")) ||
      !build_palette_button(palette, Command::add_list_box, _("List box")) ||
      !build_palette_button(palette, Command::add_button_group, _("Button group")) ||
      !build_palette_button(palette, Command::add_navigation_drawer, _("Navigation drawer")) ||
      !build_palette_button(palette, Command::add_app_bar, _("App bar")) ||
      !build_palette_button(palette, Command::add_app_bar_action, _("App bar action")) ||
      !build_palette_button(palette, Command::add_menu_button, _("Action menu")) ||
      !build_palette_button(palette, Command::add_menu_item, _("Menu item")) ||
      !build_palette_button(palette, Command::add_menu_separator, _("Menu separator")) ||
      !build_palette_button(palette, Command::add_submenu, _("Submenu")) ||
      !build_palette_button(palette, Command::add_switch, _("Switch")) ||
      !build_palette_button(palette, Command::add_checkbox, _("Checkbox")) ||
      !build_palette_button(palette, Command::add_button, _("Button")) ||
      !build_palette_button(palette, Command::add_icon_button, _("Icon button")) ||
      !build_palette_button(palette, Command::add_toggle_icon_button, _("Toggle icon button")) ||
      !build_palette_button(palette, Command::add_fab, _("Floating action button")) ||
      !build_palette_button(palette, Command::add_extended_fab, _("Extended floating action button")) ||
      !build_palette_button(palette, Command::add_split_button, _("Split button")) ||
      !build_palette_button(palette, Command::add_assist_chip, _("Assist chip")) ||
      !build_palette_button(palette, Command::add_filter_chip, _("Filter chip")) ||
      !build_palette_button(palette, Command::add_suggestion_chip, _("Suggestion chip")) ||
      !build_palette_button(palette, Command::add_input_chip, _("Input chip")) ||
      !build_palette_button(palette, Command::add_markdown, _("Markdown")) ||
      !build_palette_button(palette, Command::add_row, _("Row")) ||
      !build_palette_button(palette, Command::add_column, _("Column")) ||
      !build_palette_button(palette, Command::add_list, _("List")) ||
      !build_palette_button(palette, Command::add_list_item, _("List item")) ||
      !build_palette_button(palette, Command::add_table, _("Table")) ||
      !build_palette_button(palette, Command::add_repeat, _("Repeat")) ||
      !build_palette_button(palette, Command::add_row_selection, _("Row selection")) ||
      !build_palette_button(palette, Command::add_padding, _("Padding")) ||
      !build_palette_button(palette, Command::add_card, _("Card")) ||
      !build_palette_button(palette, Command::add_callout, _("Callout")) ||
      !build_palette_button(palette, Command::add_divider, _("Divider")) ||
      !build_palette_button(palette, Command::add_scroll, _("Vertical scroll area")) ||
      !build_palette_button(palette, Command::add_horizontal_scroll, _("Horizontal scroll area")) ||
      !build_palette_button(palette, Command::add_scroll_area, _("Two-axis scroll area")) ||
      !build_palette_button(palette, Command::add_fixed_grid, _("Fixed grid")) ||
      !build_palette_button(palette, Command::add_grid, _("Adaptive grid")) ||
      !build_palette_button(palette, Command::add_wrap, _("Wrap")) ||
      !build_palette_button(palette, Command::add_adaptive_box, _("Adaptive box")) ||
      !build_palette_button(palette, Command::add_alignment, _("Alignment")) ||
      !build_palette_button(palette, Command::add_centered_row, _("Centered row")) ||
      !build_palette_button(palette, Command::add_overlay, _("Overlay")) ||
      !build_palette_button(palette, Command::add_toolbar, _("Toolbar")) ||
      !build_palette_button(palette, Command::add_split_pane, _("Split pane")) ||
      !build_palette_button(palette, Command::add_tabs, _("Tabs")) ||
      !build_palette_button(palette, Command::add_tab_page, _("Tab page")) ||
      !build_palette_button(palette, Command::add_pagination, _("Pagination")) ||
      !build_palette_button(palette, Command::add_carousel, _("Carousel")) ||
      !build_palette_button(palette, Command::add_view_switcher, _("View switcher")) ||
      !build_palette_button(palette, Command::add_disclosure, _("Disclosure")) ||
      !build_palette_button(palette, Command::add_responsive, _("Responsive view")) ||
      !build_palette_button(palette, Command::add_slider, _("Slider")) ||
      !build_palette_button(palette, Command::add_stepper, _("Number stepper")) ||
      !build_palette_button(palette, Command::add_required_field, _("Required text field")) ||
      !build_palette_button(palette, Command::add_progress_indicator, _("Progress indicator")) ||
      !build_palette_button(palette, Command::add_slot, _("Native slot")) ||
      !add_child(column, palette_empty_) ||
      plainroot_ui_widget_set_visible_v1(palette_empty_, 0) != PLAINROOT_UI_RESULT_OK ||
      !add_child(column, heading(context_, _("Outline"))))
    return false;
  outline_scroll_ = plainroot_ui_vertical_scroll_area_create_v1(context_, 270, 170, 1);
  outline_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  const std::string_view order_name = _("Widget order");
  auto* order = plainroot_ui_toolbar_create_v1(context_, order_name.data(), text_length(order_name), 0);
  if (!add_child(column, outline_scroll_) || !add_child(outline_scroll_, outline_host_) ||
      !add_child(column, order) ||
      !add_child(order, icon_button(Command::move_up, PLAINROOT_UI_ICON_ARROW_UP, _("Move up"))) ||
      !add_child(order, icon_button(Command::move_down, PLAINROOT_UI_ICON_ARROW_DOWN, _("Move down"))) ||
      !add_child(order, icon_button(Command::inspect_outline, PLAINROOT_UI_ICON_EDIT, _("Inspect selection"))) ||
      !add_child(order, icon_button(Command::remove, PLAINROOT_UI_ICON_DELETE, _("Remove"))))
    return false;
  return true;
}

bool DesignerUi::build_palette_button(plainroot_ui_widget* parent, Command command, std::string_view caption) {
  auto* item = button(command, caption, PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL);
  return add_child(parent, item) && plainroot_ui_widget_set_input_callbacks_v1(
      item, drag_input, nullptr, nullptr, this) == PLAINROOT_UI_RESULT_OK;
}

void DesignerUi::palette_changed(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  const auto query = folded(field_text(widget));
  bool found = false;
  for (auto index = static_cast<std::size_t>(Command::add_label);
       index <= static_cast<std::size_t>(Command::add_view_switcher); ++index) {
    auto* button = self.buttons_[index];
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    if (plainroot_ui_widget_accessibility_v1(button, &info) != PLAINROOT_UI_RESULT_OK) continue;
    const bool match = query.isEmpty() || (info.name_utf8 &&
        folded({info.name_utf8, info.name_length}).indexOf(query) >= 0);
    (void)plainroot_ui_widget_set_visible_v1(button, match);
    found |= match;
  }
  (void)plainroot_ui_widget_set_visible_v1(self.palette_scroll_, found);
  (void)plainroot_ui_scroll_area_set_offset_v1(self.palette_scroll_, 0, 0);
  (void)plainroot_ui_widget_set_visible_v1(self.palette_empty_, !found);
}

bool DesignerUi::build_workspace(plainroot_ui_widget* parent) {
  workspace_column_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  if (!add_child(parent, workspace_column_) || !build_workspace_toolbar(workspace_column_))
    return false;

  workspace_ = plainroot_ui_overlay_create_v1(context_, 1);
  workspace_views_ = plainroot_ui_view_switcher_create_v1(context_, 1);
  auto* preview_page = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  code_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  return add_child(workspace_column_, workspace_) && add_child(workspace_, workspace_views_) &&
      add_child(workspace_views_, preview_page) && build_viewport(preview_page) &&
      add_child(workspace_views_, code_host_) && build_side_sheet(workspace_) &&
      build_component_actions(workspace_) && plainroot_ui_button_group_set_value_v1(
          view_modes_, static_cast<int>(WorkspaceView::preview)) == PLAINROOT_UI_RESULT_OK;
}

bool DesignerUi::build_workspace_toolbar(plainroot_ui_widget* parent) {
  const std::string_view toolbar_name = _("Workspace toolbar");
  auto* toolbar = plainroot_ui_toolbar_create_v1(
      context_, toolbar_name.data(), text_length(toolbar_name), 0);
  const std::string_view widgets = _("Widgets");
  start_toggle_ = plainroot_ui_toggle_icon_button_create_v1(context_, PLAINROOT_UI_ICON_MENU,
      widgets.data(), text_length(widgets), 1, 0, panel_toggled, this);
  toolbar_views_ = plainroot_ui_view_switcher_create_v1(context_, 0);
  view_modes_ = plainroot_ui_button_group_create_v1(context_, 0, view_selected, this);
  const std::string_view preview = _("Preview");
  const std::string_view code = _("Code");
  return add_child(parent, toolbar) && add_child(toolbar, start_toggle_) &&
      plainroot_ui_widget_set_tooltip_v1(start_toggle_, widgets.data(), text_length(widgets)) ==
          PLAINROOT_UI_RESULT_OK &&
      add_child(toolbar, toolbar_views_) && build_viewport_controls(toolbar_views_) &&
      build_source_controls(toolbar_views_) && add_child(toolbar, view_modes_) &&
      name_widget(view_modes_, _("Workspace view")) &&
      add_child(view_modes_, plainroot_ui_button_group_option_create_v2(
          context_, preview.data(), text_length(preview), static_cast<int>(WorkspaceView::preview),
          PLAINROOT_UI_ICON_VISIBILITY, 0)) &&
      add_child(view_modes_, plainroot_ui_button_group_option_create_v2(
          context_, code.data(), text_length(code), static_cast<int>(WorkspaceView::code),
          PLAINROOT_UI_ICON_CODE, 0)) &&
      plainroot_ui_toolbar_set_end_slot_v1(toolbar, 1) == PLAINROOT_UI_RESULT_OK;
}

bool DesignerUi::build_source_controls(plainroot_ui_widget* parent) {
  auto* tools = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, 4, 0);
  auto* format = plainroot_ui_button_group_create_v1(context_, 0, source_selected, this);
  if (!add_child(parent, tools) || !add_child(tools, format) ||
      !name_widget(format, _("Code language")))
    return false;
  auto* cpp = plainroot_ui_button_group_option_create_v1(context_, "C++", 3, 0, 1);
  if (!add_child(format, cpp) ||
      plainroot_ui_widget_set_text_direction_v1(cpp, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      !add_child(format, plainroot_ui_button_group_option_create_v1(context_, "Lua", 3, 1, 1)))
    return false;
  auto* export_button = button(Command::export_source, _("Export…"));
  const std::string_view tooltip = _("Export selected code…");
  return add_child(tools, export_button) &&
      plainroot_ui_widget_set_tooltip_v1(export_button, tooltip.data(), text_length(tooltip)) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_button_group_set_value_v1(format, 0) == PLAINROOT_UI_RESULT_OK;
}

}  // namespace plainroot::designer
