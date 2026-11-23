#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <plainroot/ui/content.h>

namespace plainroot::designer {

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
.preview-page { border-color: var(--plainroot-color-outline-variant); border-width: 1px; }
.drop-target { border-color: var(--plainroot-color-primary); border-width: 2px; }
)css";
  if (plainroot_ui_context_set_stylesheet_v1(context_, styles.data(), styles.size()) !=
      PLAINROOT_UI_RESULT_OK)
    return false;
  auto root = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F));
  auto* header = plainroot_ui_padding_create_v1(context_, 16, 10, 16, 10, 0);
  auto* toolbar = plainroot_ui_adaptive_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL,
      PLAINROOT_UI_AXIS_HORIZONTAL, 900, 8, 0);
  auto* files = plainroot_ui_adaptive_grid_create_v1(context_, 92.0F, 6, 4.0F, 4.0F, 1.0F);
  title_ = heading(context_, _("Untitled design"), PLAINROOT_UI_LABEL_TITLE_MEDIUM);
  if (!add_child(root.get(), header) || !add_child(header, toolbar) ||
      !add_child(toolbar, title_) ||
      !add_child(toolbar, files) ||
      !add_child(files, button(Command::new_document, _("New"))) ||
      !add_child(files, button(Command::open, _("Open…"))) ||
      !add_child(files, button(Command::save, _("Save"), PLAINROOT_UI_BUTTON_STYLE_FILLED)) ||
      !add_child(files, button(Command::save_as, _("Save As…"))) ||
      !add_child(files, button(Command::undo, _("Undo"))) ||
      !add_child(files, button(Command::redo, _("Redo"))))
    return false;
  (void)plainroot_ui_widget_set_surface_color_role_v1(header, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_LOW_V3);

  auto* body = plainroot_ui_padding_create_v1(context_, 12, 12, 12, 12, 1);
  auto* main = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  if (!add_child(root.get(), body) || !add_child(body, main)) return false;
  pane_selector_ = plainroot_ui_button_group_create_v1(context_, 0, pane_selected, this);
  const std::string_view design_tab = _("Design");
  const std::string_view preview_tab = _("Preview");
  if (!add_child(main, pane_selector_) ||
      !add_child(pane_selector_, plainroot_ui_button_group_option_create_v1(
          context_, design_tab.data(), text_length(design_tab), 0, 1)) ||
      !add_child(pane_selector_, plainroot_ui_button_group_option_create_v1(
          context_, preview_tab.data(), text_length(preview_tab), 1, 1)))
    return false;
  (void)plainroot_ui_button_group_set_value_v1(pane_selector_, 0);

  auto* work = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, 12, 1);
  if (!add_child(main, work) || !build_authoring(work) || !build_preview(work)) return false;
  update_panes();
  auto* footer = plainroot_ui_padding_create_v1(context_, 16, 4, 16, 4, 0);
  status_text_ = _("New design");
  status_ = label(context_, status_text_, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  if (!add_child(root.get(), footer) || !add_child(footer, status_) || !refresh()) return false;
  (void)plainroot_ui_widget_set_surface_color_role_v1(footer, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_LOW_V3);
  if (plainroot_ui_context_set_root_v1(context_, root.get()) != PLAINROOT_UI_RESULT_OK) return false;
  (void)root.release();
  return true;
}

bool DesignerUi::build_authoring(plainroot_ui_widget* parent) {
  authoring_ = plainroot_ui_padding_create_v1(context_, 12, 12, 12, 12, 0);
  auto* column = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  auto* palette = plainroot_ui_adaptive_grid_create_v1(context_, 105, 3, 4, 4, 0);
  constexpr auto tonal = PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL;
  if (!add_child(parent, authoring_) || !add_child(authoring_, column) ||
      !add_child(column, heading(context_, _("Add widget"))) ||
      !add_child(column, palette) ||
      !add_child(palette, button(Command::add_label, _("Label"), tonal)) ||
      !add_child(palette, button(Command::add_field, _("Text field"), tonal)) ||
      !add_child(palette, button(Command::add_switch, _("Switch"), tonal)) ||
      !add_child(palette, button(Command::add_button, _("Button"), tonal)) ||
      !add_child(palette, button(Command::add_markdown, _("Markdown"), tonal)) ||
      !add_child(column, heading(context_, _("Outline"))))
    return false;
  (void)plainroot_ui_widget_set_surface_color_role_v1(authoring_, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_LOW_V3);
  (void)plainroot_ui_widget_set_corner_radius_v1(authoring_, 12);

  outline_scroll_ = plainroot_ui_vertical_scroll_area_create_v1(context_, 300, 170, 2);
  outline_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  auto* order = plainroot_ui_adaptive_grid_create_v1(context_, 96, 3, 4, 4, 0);
  if (!add_child(column, outline_scroll_) || !add_child(outline_scroll_, outline_host_) ||
      !add_child(column, order) ||
      !add_child(order, button(Command::move_up, _("Move up"))) ||
      !add_child(order, button(Command::move_down, _("Move down"))) ||
      !add_child(order, button(Command::remove, _("Remove"))) ||
      !add_child(column, plainroot_ui_divider_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL,
          PLAINROOT_UI_COLOR_OUTLINE_VARIANT_V3, 0)) ||
      !add_child(column, heading(context_, _("Properties"))))
    return false;

  auto* inspector_scroll = plainroot_ui_vertical_scroll_area_create_v1(context_, 300, 140, 1);
  properties_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0);
  if (!add_child(column, inspector_scroll) || !add_child(inspector_scroll, properties_) ||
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
      !add_child(properties_, button(Command::apply, _("Apply properties"), tonal)))
    return false;
  (void)plainroot_ui_widget_set_flex_v1(buttons_[static_cast<std::size_t>(Command::apply)], 0);
  for (const auto command : {Command::add_label, Command::add_field, Command::add_switch,
                             Command::add_button, Command::add_markdown}) {
    if (plainroot_ui_widget_set_input_callbacks_v1(buttons_[static_cast<std::size_t>(command)],
            drag_input, nullptr, nullptr, this) != PLAINROOT_UI_RESULT_OK)
      return false;
  }
  return true;
}

bool DesignerUi::build_preview(plainroot_ui_widget* parent) {
  workspace_ = plainroot_ui_tabs_create_v1(context_, 1);
  const std::string_view live = _("Live preview");
  const std::string_view code = _("Generated code");
  auto* preview_page = plainroot_ui_tab_create_v1(context_, live.data(), text_length(live));
  auto* code_page = plainroot_ui_tab_create_v1(context_, code.data(), text_length(code));
  return add_child(parent, workspace_) && add_child(workspace_, preview_page) &&
      build_viewport(preview_page) && add_child(workspace_, code_page) && build_source(code_page);
}

bool DesignerUi::build_source(plainroot_ui_widget* parent) {
  auto* pad = plainroot_ui_padding_create_v1(context_, 8, 12, 8, 0, 1);
  auto* column = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  auto* tools = plainroot_ui_adaptive_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL,
      PLAINROOT_UI_AXIS_HORIZONTAL, 460, 8, 0);
  auto* format = plainroot_ui_button_group_create_v1(context_, 1, source_selected, this);
  if (!add_child(parent, pad) || !add_child(pad, column) || !add_child(column, tools) ||
      !add_child(tools, format))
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
