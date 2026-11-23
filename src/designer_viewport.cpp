#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <string>

namespace plainroot::designer {
namespace {

constexpr std::array<std::pair<unsigned, unsigned>, 3> sizes{{
    {390, 844}, {768, 1024}, {768, 1366},
}};
constexpr int custom_preset = static_cast<int>(sizes.size());

std::optional<unsigned> length_value(plainroot_ui_widget* input) {
  const auto text = field_text(input);
  if (text.empty()) return std::nullopt;
  unsigned value = 0;
  const auto end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, value);
  if (result.ec != std::errc{} || result.ptr != end || value < 240 || value > 3840)
    return std::nullopt;
  return value;
}

}  // namespace

bool DesignerUi::build_viewport(plainroot_ui_widget* parent) {
  auto* pad = plainroot_ui_padding_create_v1(context_, 8, 12, 8, 0, 1);
  auto* panel = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  auto* settings = plainroot_ui_adaptive_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL,
      PLAINROOT_UI_AXIS_HORIZONTAL, 500, 8, 0);
  if (!add_child(parent, pad) || !add_child(pad, panel) || !add_child(panel, settings))
    return false;

  const std::string_view size = _("Viewport size");
  auto* presets = plainroot_ui_dropdown_create_v1(context_, size.data(), text_length(size),
                                                  1, preset_selected, this);
  if (!add_child(settings, presets) || !name_widget(presets, size)) return false;
  const std::array<std::string_view, 4> names{_("Phone"), _("Tablet"), _("Laptop"), _("Custom")};
  for (std::size_t index = 0; index < names.size(); ++index) {
    const auto name = names[index];
    if (!add_child(presets, plainroot_ui_list_box_option_create_v1(
            context_, name.data(), text_length(name), static_cast<int>(index), 0)))
      return false;
  }
  (void)plainroot_ui_dropdown_set_value_v1(presets, preset_);

  orientation_ = plainroot_ui_button_group_create_v1(context_, 1, orientation_selected, this);
  const std::string_view portrait = _("Portrait");
  const std::string_view landscape = _("Landscape");
  if (!add_child(settings, orientation_) ||
      !name_widget(orientation_, _("Viewport orientation")) ||
      !add_child(orientation_, plainroot_ui_button_group_option_create_v1(
          context_, portrait.data(), text_length(portrait), 0, 1)) ||
      !add_child(orientation_, plainroot_ui_button_group_option_create_v1(
          context_, landscape.data(), text_length(landscape), 1, 1)))
    return false;
  (void)plainroot_ui_button_group_set_value_v1(orientation_, 0);

  custom_ = plainroot_ui_adaptive_grid_create_v1(context_, 104, 3, 8, 4, 0);
  if (!add_child(panel, custom_) ||
      !add_property(custom_, custom_width_, _("Width"), 4) ||
      !add_property(custom_, custom_height_, _("Height"), 4) ||
      !add_child(custom_, button(Command::apply_viewport, _("Resize"), PLAINROOT_UI_BUTTON_STYLE_OUTLINED)))
    return false;

  dimensions_ = label(context_, "", PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  stage_ = plainroot_ui_scroll_area_create_v1(context_, 260, 280, 1);
  auto* page = plainroot_ui_vertical_scroll_area_create_v1(context_, 0, 0, 1);
  auto* content = plainroot_ui_padding_create_v1(context_, 16, 16, 16, 16, 0);
  if (!add_child(panel, dimensions_) || !add_child(panel, stage_) ||
      !name_widget(stage_, _("Preview viewport")) || !add_child(stage_, page) ||
      !name_widget(page, _("Rendered design")) || !add_child(page, content) ||
      !preview_.initialize(context_, content, drag_input, this))
    return false;

  (void)plainroot_ui_widget_set_surface_color_role_v1(stage_, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_HIGH_V3);
  (void)plainroot_ui_widget_set_surface_color_role_v1(page, PLAINROOT_UI_COLOR_SURFACE_V3);
  constexpr std::string_view page_style = "preview-page";
  (void)plainroot_ui_widget_set_style_classes_v1(page, page_style.data(), text_length(page_style));
  preview_page_ = page;
  update_viewport();
  return true;
}

void DesignerUi::update_viewport() {
  if (!stage_ || !preview_page_) return;
  const bool custom = preset_ == custom_preset;
  auto [width, height] = custom ? std::pair{custom_short_, custom_long_} : sizes[preset_];
  if (landscape_) std::swap(width, height);

  (void)plainroot_ui_widget_set_visible_v1(custom_, custom);
  if (custom) {
    replace_text(custom_width_.input, std::to_string(width));
    replace_text(custom_height_.input, std::to_string(height));
  }
  (void)plainroot_ui_scroll_area_set_content_size_v1(stage_, static_cast<float>(width),
                                                    static_cast<float>(height));
  replace_text(dimensions_, std::to_string(width) + " × " + std::to_string(height));
  (void)plainroot_ui_widget_set_text_direction_v1(dimensions_, PLAINROOT_UI_TEXT_LTR);
}

void DesignerUi::apply_viewport() {
  const auto width = length_value(custom_width_.input);
  const auto height = length_value(custom_height_.input);
  if (!width || !height) {
    status(_("Enter a width and height from 240 to 3840."));
    return;
  }
  custom_short_ = std::min(*width, *height);
  custom_long_ = std::max(*width, *height);
  landscape_ = *width > *height;
  (void)plainroot_ui_button_group_set_value_v1(orientation_, landscape_ ? 1 : 0);
  update_viewport();
}

void DesignerUi::preset_selected(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  std::int32_t value = 0;
  std::uint32_t has_value = 0;
  if (plainroot_ui_dropdown_get_value_v1(widget, &value, &has_value) != PLAINROOT_UI_RESULT_OK ||
      !has_value || value < 0 || value > custom_preset)
    return;
  self.preset_ = value;
  if (value != custom_preset) {
    self.landscape_ = value == 2;
    if (self.orientation_)
      (void)plainroot_ui_button_group_set_value_v1(self.orientation_, self.landscape_ ? 1 : 0);
  }
  self.update_viewport();
}

void DesignerUi::orientation_selected(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  std::int32_t value = 0;
  std::uint32_t has_value = 0;
  if (plainroot_ui_button_group_get_value_v1(widget, &value, &has_value) !=
      PLAINROOT_UI_RESULT_OK || !has_value)
    return;
  self.landscape_ = value == 1;
  self.update_viewport();
}

}  // namespace plainroot::designer
