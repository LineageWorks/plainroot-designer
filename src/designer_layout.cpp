#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <plainroot/ui/content.h>

namespace plainroot::designer {
namespace {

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

DesignerUi::DesignerUi(plainroot_ui_context* context, std::uint32_t text_direction)
    : context_(context), text_direction_(text_direction) {}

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
.drop-target { border-color: var(--plainroot-color-primary); border-width: 2px; }
)css";
  if (plainroot_ui_context_set_stylesheet_v1(context_, styles.data(), styles.size()) !=
      PLAINROOT_UI_RESULT_OK)
    return false;
  auto root = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F));
  if (!build_app_bar(root.get())) return false;

  auto* body = plainroot_ui_padding_create_v1(context_, 12, 12, 12, 12, 1);
  auto* main = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  if (!add_child(root.get(), body) || !add_child(body, main) || !build_panel_controls(main))
    return false;

  work_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, 12, 1);
  empty_state_ = plainroot_ui_alignment_create_v1(context_, PLAINROOT_UI_ALIGN_CENTER,
                                                  PLAINROOT_UI_ALIGN_CENTER, 1);
  if (!add_child(main, work_) || !build_start_panel(work_) || !build_workspace(work_) ||
      !build_end_panel(work_) ||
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

bool DesignerUi::build_panel_controls(plainroot_ui_widget* parent) {
  panel_controls_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, 8, 0);
  const auto add_toggle = [this](plainroot_ui_widget*& toggle, std::uint32_t icon,
                                  std::string_view name) {
    auto slot = own_widget(plainroot_ui_alignment_create_v1(
        context_, PLAINROOT_UI_ALIGN_CENTER, PLAINROOT_UI_ALIGN_CENTER, 0));
    auto widget = own_widget(plainroot_ui_toggle_icon_button_create_v1(context_, icon,
        name.data(), text_length(name), 1, 0, panel_toggled, this));
    if (plainroot_ui_widget_set_tooltip_v1(widget.get(), name.data(), text_length(name)) !=
        PLAINROOT_UI_RESULT_OK)
      return false;
    toggle = widget.get();
    return add_child(slot.get(), widget.release()) && add_child(panel_controls_, slot.release());
  };

  auto* center = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  const std::string_view toolbar_name = _("Workspace toolbar");
  workspace_toolbar_ = plainroot_ui_toolbar_create_v1(context_, toolbar_name.data(),
                                                      text_length(toolbar_name), 0);
  return add_child(parent, panel_controls_) &&
      add_toggle(start_toggle_, PLAINROOT_UI_ICON_START_PANEL, _("Widgets")) &&
      add_child(panel_controls_, center) && add_child(center, workspace_toolbar_) &&
      add_toggle(end_toggle_, PLAINROOT_UI_ICON_END_PANEL, _("Inspector"));
}

bool DesignerUi::build_start_panel(plainroot_ui_widget* parent) {
  auto* column = attach_panel(context_, parent, start_panel_, _("Widget panel"));
  if (!column) return false;
  auto* palette = plainroot_ui_wrap_create_v1(context_, 4, 4, 0);
  constexpr auto tonal = PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL;
  if (!add_child(column, heading(context_, _("Add widget"))) ||
      !add_child(column, palette) ||
      !add_child(palette, button(Command::add_label, _("Label"), tonal)) ||
      !add_child(palette, button(Command::add_field, _("Text field"), tonal)) ||
      !add_child(palette, button(Command::add_switch, _("Switch"), tonal)) ||
      !add_child(palette, button(Command::add_button, _("Button"), tonal)) ||
      !add_child(palette, button(Command::add_markdown, _("Markdown"), tonal)) ||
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
      !add_child(order, icon_button(Command::remove, PLAINROOT_UI_ICON_DELETE, _("Remove"))))
    return false;
  for (const auto command : {Command::add_label, Command::add_field, Command::add_switch,
                             Command::add_button, Command::add_markdown}) {
    if (plainroot_ui_widget_set_input_callbacks_v1(buttons_[static_cast<std::size_t>(command)],
            drag_input, nullptr, nullptr, this) != PLAINROOT_UI_RESULT_OK)
      return false;
  }
  return true;
}

bool DesignerUi::build_end_panel(plainroot_ui_widget* parent) {
  auto* column = attach_panel(context_, parent, end_panel_, _("Inspector panel"));
  if (!column || !add_child(column, heading(context_, _("View settings")))) return false;
  const std::string_view outlines = _("Widget outlines");
  auto* option = plainroot_ui_alignment_create_v1(context_, PLAINROOT_UI_ALIGN_START,
                                                   PLAINROOT_UI_ALIGN_CENTER, 0);
  if (!add_child(column, option) || !add_child(option, plainroot_ui_chip_create_v2(
          context_, PLAINROOT_UI_CHIP_FILTER, outlines.data(), text_length(outlines),
          0, 1, 0, outlines_changed, this)) ||
      !add_child(column, plainroot_ui_divider_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL,
          PLAINROOT_UI_COLOR_OUTLINE_VARIANT_V3, 0)) ||
      !add_child(column, heading(context_, _("Properties"))))
    return false;
  properties_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0);
  if (!add_child(column, properties_) ||
      !add_property(properties_, caption_, _("Widget label"), maximum_label_bytes) ||
      !add_property(properties_, sample_, _("Initial text"), maximum_value_bytes) ||
      !add_property(properties_, markdown_, _("Sample Markdown"), maximum_value_bytes, true) ||
      !add_property(properties_, action_name_, _("Action ID"), maximum_action_bytes))
    return false;
  (void)plainroot_ui_widget_set_text_direction_v1(action_name_.input, PLAINROOT_UI_TEXT_LTR);
  const std::string_view checked = _("Initially on");
  checked_ = plainroot_ui_switch_create_v1(context_, checked.data(), text_length(checked),
                                         0, 0, nullptr, nullptr);
  if (!add_child(properties_, checked_) ||
      !add_child(properties_, button(Command::apply, _("Apply properties"),
                                      PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL)))
    return false;
  (void)plainroot_ui_widget_set_flex_v1(buttons_[static_cast<std::size_t>(Command::apply)], 0);
  return true;
}

bool DesignerUi::build_workspace(plainroot_ui_widget* parent) {
  workspace_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  auto* modes = plainroot_ui_button_group_create_v1(context_, 0, view_selected, this);
  const std::string_view preview = _("Preview");
  const std::string_view code = _("Code");
  if (!add_child(parent, workspace_) ||
      !build_viewport_controls(workspace_toolbar_) || !add_child(workspace_toolbar_, modes) ||
      !name_widget(modes, _("Workspace view")) ||
      !add_child(modes, plainroot_ui_button_group_option_create_v2(
          context_, preview.data(), text_length(preview), static_cast<int>(WorkspaceView::preview),
          PLAINROOT_UI_ICON_VISIBILITY, 0)) ||
      !add_child(modes, plainroot_ui_button_group_option_create_v2(
          context_, code.data(), text_length(code), static_cast<int>(WorkspaceView::code),
          PLAINROOT_UI_ICON_CODE, 0)) ||
      plainroot_ui_toolbar_set_end_slot_v1(workspace_toolbar_, 1) != PLAINROOT_UI_RESULT_OK)
    return false;

  workspace_views_ = plainroot_ui_view_switcher_create_v1(context_, 1);
  auto* preview_page = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  auto* code_page = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  return add_child(workspace_, workspace_views_) && add_child(workspace_views_, preview_page) &&
      build_viewport(preview_page) && add_child(workspace_views_, code_page) && build_source(code_page) &&
      plainroot_ui_button_group_set_value_v1(modes, static_cast<int>(WorkspaceView::preview)) ==
          PLAINROOT_UI_RESULT_OK;
}

bool DesignerUi::build_source(plainroot_ui_widget* column) {
  auto* tools = plainroot_ui_adaptive_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL,
      PLAINROOT_UI_AXIS_HORIZONTAL, 460, 8, 0);
  auto* format = plainroot_ui_button_group_create_v1(context_, 1, source_selected, this);
  if (!add_child(column, tools) || !add_child(tools, format))
    return false;
  auto* cpp = plainroot_ui_button_group_option_create_v1(context_, "C++", 3, 0, 1);
  if (!add_child(format, cpp) ||
      plainroot_ui_widget_set_text_direction_v1(cpp, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      !add_child(format, plainroot_ui_button_group_option_create_v1(context_, "Lua", 3, 1, 1)))
    return false;
  (void)plainroot_ui_button_group_set_value_v1(format, 0);
  code_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  return add_child(tools, button(Command::export_source, _("Export selected code…"))) &&
         add_child(column, code_host_);
}

}  // namespace plainroot::designer
