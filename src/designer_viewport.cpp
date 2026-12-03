#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <plainroot/render/canvas.hpp>
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <string>

namespace plainroot::designer {

int DesignerUi::render_measurements(void* data, const plainroot_ui_rect_v1* bounds,
    const plainroot_ui_theme_v1* theme, plainroot_render_command_list_v2* commands) {
  auto& self = *static_cast<DesignerUi*>(data);
  const auto clear_measurement = [&] {
    if (!self.measurement_description_.empty()) {
      (void)plainroot_ui_widget_set_accessible_description_v1(self.measurement_widget_, "", 0);
      self.measurement_description_.clear();
    }
    return 1;
  };
  if (self.responsive_selection_hidden_) return clear_measurement();
  const auto item = std::ranges::find(self.preview_.items(), self.selection_, &DesignWidget::id);
  if (item == self.preview_.items().end()) return clear_measurement();
  plainroot_ui_rect_v1 rect{};
  rect.struct_size = sizeof(rect);
  if (plainroot_ui_widget_bounds_v1(item->widget, &rect) != PLAINROOT_UI_RESULT_OK ||
      rect.width <= 0 || rect.height <= 0) return clear_measurement();
  std::array<char, 80> text{};
  const int length = std::snprintf(text.data(), text.size(), _("%.0f × %.0f px"), rect.width, rect.height);
  if (length <= 0 || static_cast<std::size_t>(length) >= text.size()) return 0;
  if (self.measurement_description_ != text.data()) {
    if (plainroot_ui_widget_set_accessible_description_v1(self.measurement_widget_, text.data(), length) !=
        PLAINROOT_UI_RESULT_OK) return 0;
    self.measurement_description_ = text.data();
  }
  const plainroot_render_text_layout_options_v1 options{
      sizeof(options), text.data(), static_cast<std::uint32_t>(length), theme->font_size,
      PLAINROOT_RENDER_TEXT_LTR, 0, "en"};
  std::unique_ptr<plainroot_render_text_layout, decltype(&plainroot_render_text_layout_destroy)> layout(
      plainroot_render_text_layout_create_v1(self.measurement_font_.get(), &options),
      plainroot_render_text_layout_destroy);
  if (!layout) return 0;
  const auto& rgba = theme->colors[PLAINROOT_UI_COLOR_TEXT_PRIMARY];
  plainroot::render::Canvas2D canvas(commands, {bounds->x, bounds->y, bounds->width, bounds->height});
  return canvas.draw_text_layout(layout.get(), {bounds->x, bounds->y + theme->font_size},
      {rgba[0], rgba[1], rgba[2], rgba[3]}) && canvas.finish();
}

namespace {

constexpr std::array<std::pair<unsigned, unsigned>, 3> sizes{{
    {390, 844}, {768, 1024}, {768, 1366},
}};
constexpr std::size_t custom_preset = sizes.size();
constexpr unsigned minimum_preview_dimension = 240;
constexpr std::array zoom_percentages{0, 25, 50, 75, 100, 125, 150, 200};

std::optional<unsigned> length_value(plainroot_ui_widget* input) {
  const auto text = field_text(input);
  if (text.empty()) return std::nullopt;
  unsigned value = 0;
  const auto end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, value);
  if (result.ec != std::errc{} || result.ptr != end || value < minimum_preview_dimension || value > 3840)
    return std::nullopt;
  return value;
}

}  // namespace

bool DesignerUi::build_viewport_controls(plainroot_ui_widget* parent) {
  auto* controls = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, 4, 0);
  viewport_tools_ = controls;
  if (!add_child(parent, controls) ||
      !add_menu_anchor(controls, viewport_menu_, _("Viewport size"), PLAINROOT_UI_ICON_DEVICES) ||
      !add_child(controls, icon_button(Command::rotate_viewport,
                                       PLAINROOT_UI_ICON_SCREEN_ROTATION, _("Rotate viewport"))))
    return false;

  const std::array<std::string_view, 4> names{_("Phone"), _("Tablet"), _("Laptop"), _("Custom…")};
  for (std::size_t index = 0; index < names.size(); ++index) {
    if (index == custom_preset) {
      breakpoint_menu_separator_ = plainroot_ui_menu_separator_create_v1(context_, 0);
      if (!add_child(viewport_menu_.menu, breakpoint_menu_separator_) ||
          !add_menu_item(viewport_menu_, Command::preview_below_breakpoint, _("Just below breakpoint")) ||
          !add_menu_item(viewport_menu_, Command::preview_at_breakpoint, _("At breakpoint"))) return false;
    }
    const auto name = names[index];
    viewport_presets_[index] = {this, index};
    auto* option = plainroot_ui_menu_radio_item_create_v1(context_, name.data(), text_length(name), index == preset_, 0,
        preset_selected, &viewport_presets_[index]);
    if (!add_child(viewport_menu_.menu, option)) return false;
    if (index == custom_preset) custom_viewport_item_ = option;
  }
  if (!add_menu_anchor(controls, zoom_menu_, _("Zoom"), PLAINROOT_UI_ICON_ZOOM_IN) ||
      !add_child(controls, icon_button(
          Command::view_settings, PLAINROOT_UI_ICON_SETTINGS, _("View settings"))))
    return false;
  for (std::size_t index = 0; index < zoom_percentages.size(); ++index) {
    const int percentage = zoom_percentages[index];
    const std::string name = percentage == 0 ? _("Fit to window")
        : std::to_string(percentage) + "%";
    zoom_presets_[index] = {this, index};
    if (!add_child(zoom_menu_.menu, plainroot_ui_menu_radio_item_create_v1(
            context_, name.data(), text_length(name), percentage == 100, 0,
            zoom_selected, &zoom_presets_[index])))
      return false;
  }

  auto* size_slot = plainroot_ui_alignment_create_v1(context_, PLAINROOT_UI_ALIGN_START,
                                                      PLAINROOT_UI_ALIGN_CENTER, 0);
  dimensions_ = label(context_, "", PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  return add_child(controls, size_slot) && add_child(size_slot, dimensions_) &&
      plainroot_ui_widget_set_minimum_size_v1(size_slot, 0, 40) == PLAINROOT_UI_RESULT_OK;
}

bool DesignerUi::build_viewport(plainroot_ui_widget* panel) {
  custom_ = plainroot_ui_adaptive_grid_create_v1(context_, 104, 3, 8, 4, 0);
  if (!add_child(panel, custom_) ||
      !add_property(custom_, custom_width_, _("Width"), 4) ||
      !add_property(custom_, custom_height_, _("Height"), 4) ||
      !add_child(custom_, button(Command::apply_viewport, _("Resize"), PLAINROOT_UI_BUTTON_STYLE_OUTLINED)))
    return false;

  add_first_ = plainroot_ui_alignment_create_v1(context_, PLAINROOT_UI_ALIGN_START,
                                                       PLAINROOT_UI_ALIGN_CENTER, 0);
  if (!add_child(panel, add_first_) || !add_child(add_first_, button(
      Command::open_palette, _("Add widget"), PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL))) return false;

  responsive_indicator_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, 8, 0);
  responsive_branch_ = label(context_, "", PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  responsive_name_ = plainroot_ui_label_create_v1(context_, "", 0, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 1);
  reveal_outline_slot_ = plainroot_ui_alignment_create_v1(context_, PLAINROOT_UI_ALIGN_START,
                                                          PLAINROOT_UI_ALIGN_CENTER, 0);
  if (!add_child(panel, responsive_indicator_) || !add_child(responsive_indicator_, responsive_branch_) ||
      !add_child(responsive_indicator_, responsive_name_) ||
      plainroot_ui_label_set_overflow_tooltip_v1(responsive_name_, 1) != PLAINROOT_UI_RESULT_OK ||
      !add_child(panel, reveal_outline_slot_) || !add_child(reveal_outline_slot_, button(
          Command::reveal_outline, _("Reveal hidden widget in outline"), PLAINROOT_UI_BUTTON_STYLE_FLAT)) ||
      plainroot_ui_widget_set_visible_v1(responsive_indicator_, 0) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_visible_v1(reveal_outline_slot_, 0) != PLAINROOT_UI_RESULT_OK)
    return false;

  stage_ = plainroot_ui_scroll_area_create_v1(context_, 260, 280, 1);
  auto* page = plainroot_ui_vertical_scroll_area_create_v1(context_, 0, 0, 1);
  if (!add_child(panel, stage_) ||
      !name_widget(stage_, _("Preview viewport")) || !add_child(stage_, page) ||
      !name_widget(page, _("Rendered design")) ||
      !preview_.initialize(context_, page, drag_input, this) || !build_blueprint_outline(panel))
    return false;

  (void)plainroot_ui_widget_set_surface_color_role_v1(stage_, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_HIGH_V3);
  (void)plainroot_ui_widget_set_surface_color_role_v1(page, PLAINROOT_UI_COLOR_SURFACE_V3);
  constexpr std::string_view page_style = "preview-page";
  (void)plainroot_ui_widget_set_style_classes_v1(page, page_style.data(), text_length(page_style));
  preview_page_ = page;
  update_viewport();
  return true;
}

std::pair<unsigned, unsigned> DesignerUi::viewport_size() const {
  auto [width, height] = preset_ == custom_preset ? std::pair{custom_short_, custom_long_} : sizes[preset_];
  if (landscape_) std::swap(width, height);
  return {width, height};
}

void DesignerUi::update_viewport() {
  if (!stage_ || !preview_page_) return;
  if (sheet_ == Sheet::proposal) dismiss_sheet(false);
  const auto [width, height] = viewport_size();
  preview_.set_viewport_size(width, height);

  (void)plainroot_ui_widget_set_visible_v1(custom_, editing_viewport_);
  if (editing_viewport_) {
    replace_text(custom_width_.input, std::to_string(width));
    replace_text(custom_height_.input, std::to_string(height));
  }
  (void)plainroot_ui_scroll_area_set_content_size_v1(stage_, static_cast<float>(width),
                                                    static_cast<float>(height));
  replace_text(dimensions_, std::to_string(width) + " × " + std::to_string(height));
  (void)plainroot_ui_widget_set_text_direction_v1(dimensions_, PLAINROOT_UI_TEXT_LTR);
  if (component_actions_) update_component_actions();
}

void DesignerUi::update_responsive_indicator() {
  const auto branch = preview_.responsive_state();
  responsive_selection_hidden_ = branch && branch->selection_hidden;
  auto* below = buttons_[static_cast<std::size_t>(Command::preview_below_breakpoint)];
  auto* at = buttons_[static_cast<std::size_t>(Command::preview_at_breakpoint)];
  (void)plainroot_ui_widget_set_visible_v1(breakpoint_menu_separator_, branch.has_value());
  (void)plainroot_ui_widget_set_visible_v1(below, branch.has_value());
  (void)plainroot_ui_widget_set_visible_v1(at, branch.has_value());
  (void)plainroot_ui_widget_set_enabled_v1(below, branch && branch->breakpoint > minimum_preview_dimension);
  (void)plainroot_ui_widget_set_visible_v1(responsive_indicator_, branch.has_value());
  (void)plainroot_ui_widget_set_visible_v1(reveal_outline_slot_,
                                        responsive_selection_hidden_ && sheet_ != Sheet::proposal);
  if (!branch) return;

  std::array<char, 128> status{};
  std::snprintf(status.data(), status.size(), branch->wide ? _("Wide branch at %u and above")
                                                         : _("Narrow branch below %u"), branch->breakpoint);
  replace_text(responsive_branch_, status.data());
  replace_text(responsive_name_, branch->label);
}

void DesignerUi::apply_viewport() {
  const auto width = length_value(custom_width_.input);
  const auto height = length_value(custom_height_.input);
  if (!width || !height) {
    status(_("Enter a width and height from 240 to 3840."));
    return;
  }
  set_custom_viewport(*width, *height);
}

void DesignerUi::set_custom_viewport(unsigned width, unsigned height) {
  preset_ = custom_preset;
  custom_short_ = std::min(width, height);
  custom_long_ = std::max(width, height);
  landscape_ = width > height;
  editing_viewport_ = false;
  (void)plainroot_ui_menu_radio_item_set_selected_v1(custom_viewport_item_, 1);
  update_viewport();
}

void DesignerUi::preview_breakpoint(bool below) {
  const auto branch = preview_.responsive_state();
  if (!branch || (below && branch->breakpoint <= minimum_preview_dimension)) return;
  cancel_drag();
  set_custom_viewport(branch->breakpoint - (below ? 1u : 0u), viewport_size().second);
}

void DesignerUi::preset_selected(void* data, plainroot_ui_widget*) {
  const auto& choice = *static_cast<MenuChoice*>(data);
  auto& self = *choice.owner;
  self.preset_ = choice.index;
  self.editing_viewport_ = choice.index == custom_preset;
  if (!self.editing_viewport_) self.landscape_ = choice.index == 2;
  self.update_viewport();
}

void DesignerUi::zoom_selected(void* data, plainroot_ui_widget*) {
  const auto& choice = *static_cast<MenuChoice*>(data);
  auto& self = *choice.owner;
  self.cancel_drag();
  (void)plainroot_ui_scroll_area_set_content_scale_v1(
      self.stage_, static_cast<float>(zoom_percentages[choice.index]) / 100.0F);
}

}  // namespace plainroot::designer
