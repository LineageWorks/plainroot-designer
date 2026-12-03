#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <plainroot/ui/content.h>

namespace plainroot::designer {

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
  auto* messages = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 4, 0);
  status_text_ = _("New design");
  status_ = label(context_, status_text_, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  recovery_error_ = label(context_, _("Could not update the recovery draft."), PLAINROOT_UI_COLOR_ERROR_V3);
  if (!add_child(root.get(), footer) || !add_child(footer, messages) || !add_child(messages, status_) ||
      !add_child(messages, recovery_error_) ||
      plainroot_ui_widget_set_visible_v1(recovery_error_, 0) != PLAINROOT_UI_RESULT_OK || !refresh()) return false;
  (void)plainroot_ui_widget_set_surface_color_role_v1(footer, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_LOW_V3);
  if (plainroot_ui_context_set_root_v1(context_, root.get()) != PLAINROOT_UI_RESULT_OK) return false;
  (void)root.release();
  return true;
}

bool DesignerUi::build_blueprint_outline(plainroot_ui_widget* parent) {
  blueprint_outline_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 4, 0);
  plainroot_toolkit_font_resolver_options_v1 options{};
  options.struct_size = sizeof(options);
  std::unique_ptr<plainroot_toolkit_font_set, decltype(&plainroot_toolkit_font_set_destroy)> fonts(
      plainroot_toolkit_font_set_create_v1(&options), plainroot_toolkit_font_set_destroy);
  plainroot_toolkit_font_face_info_v1 face{};
  face.struct_size = sizeof(face);
  if (!fonts || !plainroot_toolkit_font_set_face_v1(fonts.get(), 0, &face)) return false;
  const plainroot_render_text_context_options_v1 text_options{
      sizeof(text_options), face.font_data, face.font_data_size, face.face_index};
  measurement_font_.reset(plainroot_render_text_context_create_v1(&text_options));
  measurement_widget_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  if (!measurement_font_ || !add_child(parent, blueprint_outline_) ||
      !add_child(blueprint_outline_, heading(context_, _("Widget size"))) ||
      !add_child(blueprint_outline_, measurement_widget_) || !name_widget(measurement_widget_, _("Widget size")) ||
      plainroot_ui_widget_set_minimum_size_v1(measurement_widget_, 0, 28) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_render_callback_v1(measurement_widget_, render_measurements, this) != PLAINROOT_UI_RESULT_OK)
    return false;
  outline_scroll_ = plainroot_ui_vertical_scroll_area_create_v1(context_, 270, 120, 0);
  outline_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  outline_path_ = label(context_, "", PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  const std::string_view order_name = _("Widget order");
  auto* order = plainroot_ui_toolbar_create_v1(context_, order_name.data(), text_length(order_name), 0);
  if (!add_child(blueprint_outline_, heading(context_, _("Outline"))) ||
      !add_child(blueprint_outline_, outline_path_) ||
      plainroot_ui_label_set_overflow_tooltip_v1(outline_path_, 1) != PLAINROOT_UI_RESULT_OK ||
      !add_child(blueprint_outline_, outline_scroll_) || !name_widget(outline_scroll_, _("Outline")) ||
      !add_child(outline_scroll_, outline_host_) ||
      !add_child(blueprint_outline_, order) ||
      !add_child(order, icon_button(Command::move_up, PLAINROOT_UI_ICON_ARROW_UP, _("Move up"))) ||
      !add_child(order, icon_button(Command::move_down, PLAINROOT_UI_ICON_ARROW_DOWN, _("Move down"))) ||
      !add_child(order, icon_button(Command::inspect_outline, PLAINROOT_UI_ICON_EDIT, _("Inspect selection"))) ||
      !add_child(order, icon_button(Command::show_widget_code, PLAINROOT_UI_ICON_CODE, _("Show widget code"))) ||
      !add_child(order, icon_button(Command::remove, PLAINROOT_UI_ICON_DELETE, _("Remove"))))
    return false;
  return plainroot_ui_widget_set_visible_v1(blueprint_outline_, 0) == PLAINROOT_UI_RESULT_OK;
}

bool DesignerUi::build_workspace(plainroot_ui_widget* parent) {
  workspace_column_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  if (!add_child(parent, workspace_column_) || !build_workspace_toolbar(workspace_column_))
    return false;

  workspace_ = plainroot_ui_overlay_create_v1(context_, 1);
  workspace_views_ = plainroot_ui_view_switcher_create_v1(context_, 1);
  drop_marker_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  auto* preview_page = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  auto* code_page = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 4, 1);
  auto* code_actions = plainroot_ui_alignment_create_v1(context_, PLAINROOT_UI_ALIGN_START,
                                                        PLAINROOT_UI_ALIGN_CENTER, 0);
  code_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  return add_child(workspace_column_, workspace_) && add_child(workspace_, workspace_views_) &&
      add_child(workspace_views_, preview_page) && build_viewport(preview_page) &&
      add_child(workspace_views_, code_page) && add_child(code_page, code_actions) &&
      add_child(code_actions, button(Command::reveal_code_widget, _("Reveal widget in Blueprint"),
                                      PLAINROOT_UI_BUTTON_STYLE_FLAT)) &&
      add_child(code_page, code_host_) && add_child(workspace_, drop_marker_) &&
      plainroot_ui_widget_set_visible_v1(drop_marker_, 0) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_enabled_v1(drop_marker_, 0) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_render_callback_v1(drop_marker_, render_drop_marker, this) == PLAINROOT_UI_RESULT_OK &&
      build_side_sheet(workspace_) &&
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
  const std::string_view blueprint = _("Blueprint");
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
      add_child(view_modes_, plainroot_ui_button_group_option_create_v1(
          context_, blueprint.data(), text_length(blueprint), static_cast<int>(WorkspaceView::blueprint), 0)) &&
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
