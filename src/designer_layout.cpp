#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <plainroot/ui/content.h>

namespace plainroot::designer {
namespace {

const plainroot_ui_widget* focused_in(const plainroot_ui_widget* widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(widget, &info) != PLAINROOT_UI_RESULT_OK) return nullptr;
  if (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) return widget;
  std::size_t count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(widget, &count) != PLAINROOT_UI_RESULT_OK) return nullptr;
  for (std::size_t index = 0; index < count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(widget, index, &child) == PLAINROOT_UI_RESULT_OK)
      if (const auto* focused = focused_in(child)) return focused;
  }
  return nullptr;
}

bool focus(const plainroot_ui_widget* widget) {
  return widget && plainroot_ui_widget_accessibility_perform_action_v1(const_cast<plainroot_ui_widget*>(widget),
      PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) == PLAINROOT_UI_RESULT_OK;
}

bool move_between(plainroot_ui_widget* widget, plainroot_ui_widget* from, plainroot_ui_widget* to) {
  if (plainroot_ui_widget_remove_child_v1(from, widget) != PLAINROOT_UI_RESULT_OK) return false;
  if (plainroot_ui_widget_add_child_v1(to, widget) == PLAINROOT_UI_RESULT_OK) return true;
  (void)plainroot_ui_widget_add_child_v1(from, widget);
  return false;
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
.blueprint-layout { opacity: 0; }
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

  auto* body = plainroot_ui_padding_create_v1(context_, workspace_inset, 12, workspace_inset, 12, 1);
  auto* main = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  if (!add_child(root.get(), body) || !add_child(body, main))
    return false;

  work_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, workspace_gap, 1);
  project_bar_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, 8, 0);
  project_picker_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  auto* application_settings = button(Command::application_settings, _("Application settings"));
  auto* welcome = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 12, 0);
  auto* new_application = button(Command::new_application, _("New application"),
                                 PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL);
  auto* open_design = button(Command::open, _("Open…"), PLAINROOT_UI_BUTTON_STYLE_OUTLINED);
  empty_state_ = plainroot_ui_alignment_create_v1(context_, PLAINROOT_UI_ALIGN_CENTER,
                                                  PLAINROOT_UI_ALIGN_CENTER, 1);
  if (!add_child(main, project_bar_) || !add_child(project_bar_, project_picker_host_) ||
      !add_child(project_bar_, application_settings) ||
      plainroot_ui_widget_set_flex_v1(application_settings, 0) != PLAINROOT_UI_RESULT_OK ||
      !add_child(main, work_) || !build_start_panel(work_) || !build_workspace(work_) ||
      !add_child(main, empty_state_) || !add_child(empty_state_, welcome) ||
      !add_child(welcome, heading(context_, _("Plainroot Designer"))) ||
      !add_child(welcome, label(context_, _("From concept to reality."), PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3)) ||
      !add_child(welcome, new_application) || !add_child(welcome, open_design))
    return false;
  auto* footer = plainroot_ui_padding_create_v1(context_, 16, 4, 16, 4, 0);
  auto* messages = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 4, 0);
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
  options.language = plainroot_i18n_language_tag_v1();
  std::unique_ptr<plainroot_toolkit_font_set, decltype(&plainroot_toolkit_font_set_destroy)> fonts(
      plainroot_toolkit_font_set_create_v1(&options), plainroot_toolkit_font_set_destroy);
  if (!fonts) return false;
  std::vector<plainroot_render_text_font_source_v1> faces;
  const auto count = plainroot_toolkit_font_set_face_count(fonts.get());
  faces.reserve(count);
  for (std::size_t index = 0; index < count; ++index) {
    plainroot_toolkit_font_face_info_v1 face{};
    face.struct_size = sizeof(face);
    if (!plainroot_toolkit_font_set_face_v1(fonts.get(), index, &face)) return false;
    faces.push_back({sizeof(plainroot_render_text_font_source_v1), face.font_data, face.font_data_size,
                     face.face_index, nullptr, 0});
  }
  const plainroot_render_text_context_options_v3 text_options{sizeof(text_options), faces.data(), faces.size()};
  measurement_font_.reset(plainroot_render_text_context_create_v3(&text_options));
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
      !add_child(order, icon_button(Command::edit_instance, PLAINROOT_UI_ICON_EDIT, _("Edit instance overrides"))) ||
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
  single_pane_ = plainroot_ui_overlay_create_v1(context_, 1);
  split_pane_ = plainroot_ui_split_pane_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, 0.5F,
      split_minimum_width, split_minimum_width, workspace_gap, 1);
  split_preview_host_ = plainroot_ui_overlay_create_v1(context_, 1);
  split_code_host_ = plainroot_ui_overlay_create_v1(context_, 1);
  preview_pane_ = plainroot_ui_overlay_create_v1(context_, 1);
  code_pane_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 4, 1);
  preview_sheet_host_ = plainroot_ui_overlay_create_v1(context_, 0);
  drop_marker_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  auto* preview_scroll = plainroot_ui_vertical_scroll_area_create_v1(context_, 0, 0, 1);
  auto* preview_page = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  return add_child(workspace_column_, workspace_) && add_child(workspace_, single_pane_) &&
      add_child(workspace_, split_pane_) && name_widget(split_pane_, _("Preview and code")) &&
      add_child(split_pane_, split_preview_host_) && add_child(split_pane_, split_code_host_) &&
      plainroot_ui_widget_set_visible_v1(split_pane_, 0) == PLAINROOT_UI_RESULT_OK &&
      add_child(single_pane_, preview_pane_) && add_child(single_pane_, code_pane_) &&
      add_child(preview_pane_, preview_scroll) && add_child(preview_scroll, preview_page) &&
      plainroot_ui_scroll_area_set_keyboard_navigation_v1(preview_scroll, 1) == PLAINROOT_UI_RESULT_OK &&
      build_viewport(preview_page) &&
      build_code_page(code_pane_) && add_child(preview_pane_, drop_marker_) &&
      plainroot_ui_widget_set_visible_v1(drop_marker_, 0) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_enabled_v1(drop_marker_, 0) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_render_callback_v1(drop_marker_, render_drop_marker, this) == PLAINROOT_UI_RESULT_OK &&
      add_child(preview_pane_, preview_sheet_host_) && build_side_sheet(preview_sheet_host_) &&
      build_component_actions(preview_pane_) && plainroot_ui_button_group_set_value_v1(
          view_modes_, static_cast<int>(WorkspaceView::preview)) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_dropdown_set_value_v1(compact_view_modes_, static_cast<int>(WorkspaceView::preview)) ==
          PLAINROOT_UI_RESULT_OK;
}

bool DesignerUi::build_workspace_toolbar(plainroot_ui_widget* parent) {
  const std::string_view toolbar_name = _("Workspace toolbar");
  auto* toolbar = plainroot_ui_toolbar_create_v1(
      context_, toolbar_name.data(), text_length(toolbar_name), 0);
  const std::string_view workspace_name = _("Workspace view");
  const std::string_view widgets = _("Widgets");
  start_toggle_ = plainroot_ui_toggle_icon_button_create_v1(context_, PLAINROOT_UI_ICON_MENU,
      widgets.data(), text_length(widgets), 1, 0, panel_toggled, this);
  view_modes_ = plainroot_ui_button_group_create_v1(context_, 0, view_selected, this);
  compact_view_modes_ = plainroot_ui_dropdown_create_v1(context_, workspace_name.data(), text_length(workspace_name),
      1, compact_view_selected, this);
  if (!add_child(parent, toolbar) || !add_child(toolbar, start_toggle_) ||
      plainroot_ui_widget_set_tooltip_v1(start_toggle_, widgets.data(), text_length(widgets)) != PLAINROOT_UI_RESULT_OK ||
      !build_viewport_controls(toolbar) || !build_source_controls(toolbar) ||
      !add_child(toolbar, icon_button(Command::show_problems, PLAINROOT_UI_ICON_INFO, _("Problems"))))
    return false;

  const std::array<std::string_view, 3> names{_("Preview"), _("Blueprint"), _("Code")};
  constexpr std::array<std::uint32_t, 3> icons{PLAINROOT_UI_ICON_VISIBILITY, 0, PLAINROOT_UI_ICON_CODE};
  for (std::size_t i = 0; i < names.size(); ++i) {
    const auto name = names[i];
    const auto id = static_cast<std::int32_t>(i);
    if (!add_child(view_modes_, plainroot_ui_button_group_option_create_v2(
            context_, name.data(), text_length(name), id, icons[i], 0)) ||
        !add_child(compact_view_modes_, plainroot_ui_list_box_option_create_v1(
            context_, name.data(), text_length(name), id, 0)))
      return false;
  }

  const std::string_view export_png = _("Export PNG…");
  blueprint_export_ = plainroot_ui_button_create_v1(context_, export_png.data(), text_length(export_png),
      0, activated, &actions_[static_cast<std::size_t>(Command::export_blueprint)]);
  view_switcher_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, 0, 0);
  return add_child(toolbar, blueprint_export_) &&
      plainroot_ui_button_set_style_v1(blueprint_export_, PLAINROOT_UI_BUTTON_STYLE_OUTLINED) ==
          PLAINROOT_UI_RESULT_OK && add_child(toolbar, view_switcher_) &&
      add_child(view_switcher_, view_modes_) && name_widget(view_modes_, workspace_name) &&
      add_child(view_switcher_, compact_view_modes_) && name_widget(compact_view_modes_, workspace_name) &&
      plainroot_ui_toolbar_set_end_slot_v1(toolbar, 1) == PLAINROOT_UI_RESULT_OK;
}

bool DesignerUi::build_source_controls(plainroot_ui_widget* parent) {
  auto* tools = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, 4, 0);
  source_tools_ = tools;
  auto* format = plainroot_ui_button_group_create_v1(context_, 0, source_selected, this);
  if (!add_child(parent, tools) || !add_child(tools, format) ||
      !name_widget(format, _("Code language")))
    return false;
  auto* cpp = plainroot_ui_button_group_option_create_v1(context_, "C++", 3, 0, 1);
  if (!add_child(format, cpp) ||
      plainroot_ui_widget_set_text_direction_v1(cpp, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      !add_child(format, plainroot_ui_button_group_option_create_v1(context_, "Lua", 3, 1, 1)))
    return false;
  auto* export_button = icon_button(Command::export_source, PLAINROOT_UI_ICON_DOWNLOAD, _("Export…"));
  const std::string_view tooltip = _("Export selected code…");
  const std::string_view split = _("Preview beside code");
  split_preview_toggle_ = plainroot_ui_toggle_icon_button_create_v1(context_, PLAINROOT_UI_ICON_START_PANEL,
      split.data(), text_length(split), 1, 0, split_preview_toggled, this);
  return add_child(tools, export_button) &&
      plainroot_ui_widget_set_tooltip_v1(export_button, tooltip.data(), text_length(tooltip)) ==
          PLAINROOT_UI_RESULT_OK &&
      add_child(tools, split_preview_toggle_) &&
      plainroot_ui_widget_set_tooltip_v1(split_preview_toggle_, split.data(), text_length(split)) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_button_group_set_value_v1(format, 0) == PLAINROOT_UI_RESULT_OK;
}

bool DesignerUi::split_fits() const {
  const float panel = widgets_visible() ? widgets_panel_width + workspace_gap : 0.0F;
  return workspace_visible() && window_width_ - 2 * workspace_inset - panel >=
      2 * split_minimum_width + workspace_gap;
}

bool DesignerUi::place_sheet_in_preview(bool in_preview) {
  auto* destination = in_preview ? preview_sheet_host_ : workspace_;
  if (destination == sheet_parent_) return true;
  if (!move_between(sheet_anchor_, sheet_parent_, destination)) return false;
  sheet_parent_ = destination;
  return true;
}

void DesignerUi::update_workspace_views() {
  const bool code = workspace_view_ == WorkspaceView::code;
  const bool split_available = code && split_fits();
  const bool split_requested = split_available && split_preview_enabled_;
  const auto* focused = split_requested != split_active_ ? focused_in(workspace_) : nullptr;
  const bool restore_code_focus = code && ((!split_available && focused_in(split_preview_toggle_)) ||
      (!split_requested && focused_in(viewport_tools_)));
  const bool wants_preview = !code || split_requested;
  // Keep an open inspector visible while Code takes the full workspace.
  if (sheet_ != Sheet::closed && sheet_ != Sheet::problems && !wants_preview)
    (void)place_sheet_in_preview(false);

  // Both layouts retain the same preview and source widgets, including native scroll and selection state.
  if (split_requested != split_active_) {
    auto* old_preview = split_active_ ? split_preview_host_ : single_pane_;
    auto* old_code = split_active_ ? split_code_host_ : single_pane_;
    auto* new_preview = split_requested ? split_preview_host_ : single_pane_;
    auto* new_code = split_requested ? split_code_host_ : single_pane_;
    if (move_between(preview_pane_, old_preview, new_preview)) {
      if (move_between(code_pane_, old_code, new_code)) split_active_ = split_requested;
      else (void)move_between(preview_pane_, new_preview, old_preview);
    }
  }
  const bool show_preview = preview_visible();
  (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(Command::export_blueprint)], show_preview);
  (void)plainroot_ui_widget_set_visible_v1(single_pane_, !split_active_);
  (void)plainroot_ui_widget_set_visible_v1(split_pane_, split_active_);
  (void)plainroot_ui_widget_set_visible_v1(preview_pane_, show_preview);
  (void)plainroot_ui_widget_set_visible_v1(code_pane_, code && workspace_visible());
  (void)plainroot_ui_widget_set_visible_v1(viewport_tools_, show_preview);
  (void)plainroot_ui_widget_set_visible_v1(blueprint_export_, blueprint_visible());
  (void)plainroot_ui_widget_set_visible_v1(source_tools_, code && workspace_visible());
  (void)plainroot_ui_widget_set_visible_v1(split_preview_toggle_, split_available);
  if (show_preview && sheet_ != Sheet::closed && sheet_ != Sheet::problems)
    (void)place_sheet_in_preview(true);
  if (!show_preview) close_viewport_menus();
  bool focus_lost = false;
  if (focused) {
    plainroot_ui_widget* code_text = nullptr;
    auto* block = code_review_ ? code_review_block_ : code_;
    (void)plainroot_ui_code_block_get_text_widget_v1(block, &code_text);
    focus_lost = !(focused == code_text ? focus_code_pane() : focus(focused));
  }
  if (code && workspace_visible() && (restore_code_focus || focus_lost)) (void)focus_code_pane();
}

void DesignerUi::split_preview_toggled(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  std::uint32_t selected = 0;
  if (plainroot_ui_icon_button_get_checked_v1(widget, &selected) != PLAINROOT_UI_RESULT_OK) return;
  self.split_preview_enabled_ = selected != 0;
  self.cancel_drag();
  self.update_workspace_views();
  self.update_component_actions();
}

}  // namespace plainroot::designer
