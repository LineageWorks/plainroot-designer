#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

namespace plainroot::designer {

DesignerUi::DesignerUi(plainroot_ui_context* context, std::uint32_t text_direction)
    : context_(context), text_direction_(text_direction) {}

plainroot_ui_widget* DesignerUi::button(Command command, std::string_view caption) {
  const auto index = static_cast<std::size_t>(command);
  actions_[index] = {this, command};
  auto* widget = plainroot_ui_button_create_v1(
      context_, caption.data(), text_length(caption), 1.0F, activated, &actions_[index]);
  buttons_[index] = widget;
  return widget;
}

bool DesignerUi::add_property(Property& property, std::string_view caption, std::uint32_t maximum,
                              bool multiline) {
  auto group = own_widget(plainroot_ui_form_field_create_v1(context_, caption.data(),
      text_length(caption), nullptr, 0, 4.0F, 0.0F));
  auto* input = multiline
      ? plainroot_ui_text_area_create_v1(context_, "", 0, "", 0, maximum, 4, 0.0F, nullptr, nullptr)
      : plainroot_ui_text_field_create_v1(context_, "", 0, "", 0, maximum, 0.0F, nullptr, nullptr);
  if (!add_child(group.get(), input) ||
      plainroot_ui_widget_set_accessible_name_v1(input, caption.data(), text_length(caption)) !=
          PLAINROOT_UI_RESULT_OK)
    return false;
  property = {group.get(), input};
  return add_child(properties_, group.release());
}

bool DesignerUi::build() {
  auto root = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F));
  auto* scroll = plainroot_ui_vertical_scroll_area_create_v1(context_, 0.0F, 0.0F, 1.0F);
  if (!add_child(root.get(), scroll)) return false;
  auto* padding = plainroot_ui_padding_create_v1(context_, 16.0F, 16.0F, 16.0F, 16.0F, 0.0F);
  if (!add_child(scroll, padding)) return false;
  auto* screen = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);
  if (!add_child(padding, screen)) return false;

  auto* files = plainroot_ui_adaptive_grid_create_v1(context_, 104.0F, 6, 8.0F, 8.0F, 0.0F);
  if (!add_child(screen, files) ||
      !add_child(files, button(Command::new_document, _("New"))) ||
      !add_child(files, button(Command::open, _("Open…"))) ||
      !add_child(files, button(Command::save, _("Save"))) ||
      !add_child(files, button(Command::save_as, _("Save As…"))) ||
      !add_child(files, button(Command::undo, _("Undo"))) ||
      !add_child(files, button(Command::redo, _("Redo"))))
    return false;

  auto* work = plainroot_ui_adaptive_grid_create_v1(context_, 340.0F, 2, 20.0F, 20.0F, 0.0F);
  if (!add_child(screen, work) || !build_authoring(work) || !build_preview(work)) return false;
  status_ = label(context_, _("New design"), PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  if (!add_child(root.get(), status_) || !refresh()) return false;
  if (plainroot_ui_context_set_root_v1(context_, root.get()) != PLAINROOT_UI_RESULT_OK)
    return false;
  (void)root.release();
  return true;
}

bool DesignerUi::build_authoring(plainroot_ui_widget* parent) {
  auto* column = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 10.0F, 0.0F);
  auto* palette = plainroot_ui_adaptive_grid_create_v1(context_, 108.0F, 3, 8.0F, 8.0F, 0.0F);
  if (!add_child(parent, column) || !add_child(column, label(context_, _("Add widget"))) ||
      !add_child(column, palette) ||
      !add_child(palette, button(Command::add_label, _("Label"))) ||
      !add_child(palette, button(Command::add_field, _("Text field"))) ||
      !add_child(palette, button(Command::add_switch, _("Switch"))) ||
      !add_child(palette, button(Command::add_button, _("Button"))) ||
      !add_child(palette, button(Command::add_markdown, _("Markdown"))) ||
      !add_child(column, label(context_, _("Outline"))))
    return false;

  outline_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F);
  if (!add_child(column, outline_host_)) return false;
  auto* order = plainroot_ui_adaptive_grid_create_v1(context_, 116.0F, 3, 8.0F, 8.0F, 0.0F);
  if (!add_child(column, order) ||
      !add_child(order, button(Command::move_up, _("Move up"))) ||
      !add_child(order, button(Command::move_down, _("Move down"))) ||
      !add_child(order, button(Command::remove, _("Remove"))))
    return false;

  properties_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  if (!add_child(column, properties_) ||
      !add_child(properties_, label(context_, _("Properties"))) ||
      !add_property(caption_, _("Widget label"), maximum_label_bytes) ||
      !add_property(sample_, _("Initial text"), maximum_value_bytes) ||
      !add_property(markdown_, _("Sample Markdown"), maximum_value_bytes, true) ||
      !add_property(action_name_, _("Action ID"), maximum_action_bytes))
    return false;
  (void)plainroot_ui_widget_set_text_direction_v1(action_name_.input, PLAINROOT_UI_TEXT_LTR);
  const std::string_view checked = _("Initially on");
  checked_ = plainroot_ui_switch_create_v1(context_, checked.data(), text_length(checked),
                                            0, 0.0F, nullptr, nullptr);
  return add_child(properties_, checked_) &&
         add_child(properties_, button(Command::apply, _("Apply properties")));
}

bool DesignerUi::build_preview(plainroot_ui_widget* parent) {
  auto* column = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 10.0F, 0.0F);
  if (!add_child(parent, column) ||
      !add_child(column, label(context_, _("Live preview"))) ||
      !preview_.initialize(context_, column) ||
      !add_child(column, label(context_, _("Generated code"))))
    return false;

  auto* format = plainroot_ui_button_group_create_v1(context_, 0.0F, source_selected, this);
  if (!add_child(column, format)) return false;
  auto* cpp = plainroot_ui_button_group_option_create_v1(context_, "C++", 3, 0, 1.0F);
  if (!add_child(format, cpp) ||
      plainroot_ui_widget_set_text_direction_v1(cpp, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      !add_child(format, plainroot_ui_button_group_option_create_v1(context_, "Lua", 3, 1, 1.0F)))
    return false;
  (void)plainroot_ui_button_group_set_value_v1(format, 0);
  code_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F);
  return add_child(column, button(Command::export_source, _("Export selected code…"))) &&
         add_child(column, code_host_);
}

}  // namespace plainroot::designer
