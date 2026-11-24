#include "designer_ui.hpp"
#include "designer_ui_helpers.hpp"
#include "component_appearance.hpp"

#include <utility>

namespace plainroot::designer {

bool DesignerUi::add_media_fields(plainroot_ui_widget* parent) {
  const std::string_view caption = _("Decorative");
  decorative_ = plainroot_ui_switch_create_v1(
      context_, caption.data(), text_length(caption), 0, 0, nullptr, nullptr);
  auto* choose_button = button(Command::choose_image_preview, _("Choose preview image"));
  auto* clear_button = button(Command::clear_image_preview, _("Clear preview image"));
  if (!add_property(parent, image_resource_, _("Image resource ID"), maximum_action_bytes) ||
      !add_appearance_field(parent, image_fit_, _("Image fit"),
          std::array<std::string_view, 3>{_("Fit inside"), _("Crop to fill"), _("Stretch")}) ||
      !add_appearance_field(parent, icon_color_, _("Icon color"),
          std::array<std::string_view, 4>{_("On surface"), _("Primary"), _("Secondary"), _("Error")}) ||
      !add_child(parent, decorative_) || !add_child(parent, choose_button) || !add_child(parent, clear_button) ||
      plainroot_ui_widget_set_text_direction_v1(image_resource_.input, PLAINROOT_UI_TEXT_LTR) !=
          PLAINROOT_UI_RESULT_OK)
    return false;
  for (auto* widget : {decorative_, image_resource_.input, choose_button, clear_button})
    if (plainroot_ui_widget_set_input_callbacks_v1(widget, overlay_input, nullptr, nullptr, this) !=
        PLAINROOT_UI_RESULT_OK) return false;
  return true;
}

void DesignerUi::refresh_media_fields(const Node& node) {
  const bool image = node.kind == Kind::image;
  const bool icon = node.kind == Kind::icon;
  auto* choose = buttons_[static_cast<std::size_t>(Command::choose_image_preview)];
  auto* clear = buttons_[static_cast<std::size_t>(Command::clear_image_preview)];
  (void)plainroot_ui_widget_set_visible_v1(image_resource_.group, image);
  (void)plainroot_ui_widget_set_visible_v1(image_fit_.group, image);
  (void)plainroot_ui_widget_set_visible_v1(icon_color_.group, icon);
  (void)plainroot_ui_widget_set_visible_v1(choose, image);
  (void)plainroot_ui_widget_set_visible_v1(clear, image && preview_.has_image_sample(node.image_resource));
  (void)plainroot_ui_widget_set_visible_v1(decorative_, image || icon);
  if (!image && !icon) return;
  if (image) {
    replace_text(image_resource_.input, node.image_resource);
    (void)plainroot_ui_form_field_set_error_v1(image_resource_.group, "", 0);
    (void)plainroot_ui_widget_set_enabled_v1(choose, window_ != nullptr);
  }
  const auto* style = appearance_option(node);
  const auto styles = appearance_options(node.kind);
  (void)plainroot_ui_dropdown_set_value_v1(image ? image_fit_.input : icon_color_.input,
      style ? static_cast<int32_t>(style - styles.data()) : 0);
  (void)plainroot_ui_switch_set_checked_v1(decorative_, node.decorative);
}

bool DesignerUi::read_media_fields(Node& node) {
  const bool image = node.kind == Kind::image;
  if (image) {
    node.image_resource = field_text(image_resource_.input);
    if (node.image_resource.empty() || !valid_numeric_key(node.image_resource))
      return field_error(image_resource_,
          _("Start with a letter or underscore. Use letters, digits, and underscores."));
  }
  int32_t option = 0;
  uint32_t present = 0;
  uint32_t decorative = 0;
  const auto styles = appearance_options(node.kind);
  if (plainroot_ui_dropdown_get_value_v1(image ? image_fit_.input : icon_color_.input, &option, &present) !=
          PLAINROOT_UI_RESULT_OK ||
      !present || option < 0 || static_cast<std::size_t>(option) >= styles.size() ||
      plainroot_ui_switch_get_checked_v1(decorative_, &decorative) != PLAINROOT_UI_RESULT_OK)
    return false;
  node.appearance = option == 0 ? std::string_view{} : styles[static_cast<std::size_t>(option)].token;
  node.decorative = decorative != 0;
  return true;
}

void DesignerUi::choose_image_preview() {
  const auto* node = selected_node();
  if (!node || node->kind != Kind::image || chooser_ != Chooser::none) return;
  pending_image_resource_ = node->image_resource;
  choose(Chooser::image_preview);
  if (chooser_ != Chooser::image_preview) pending_image_resource_.clear();
}

void DesignerUi::load_image_preview(std::string path) {
  auto resource = std::exchange(pending_image_resource_, {});
  if (resource.empty()) return;
  if (!preview_.set_image_sample(window_, std::move(resource), path)) {
    status(_("Could not load the preview image."));
    return;
  }
  const bool updated = refresh();
  if (updated) (void)plainroot_toolkit_window_request_redraw(window_);
  status(updated ? _("Preview image loaded.") : _("Could not update the design view."));
}

void DesignerUi::clear_image_preview() {
  const auto* node = selected_node();
  if (!node || node->kind != Kind::image) return;
  preview_.clear_image_sample(node->image_resource);
  const bool updated = refresh();
  if (updated && window_) (void)plainroot_toolkit_window_request_redraw(window_);
  status(updated ? _("Preview image cleared.") : _("Could not update the design view."));
}

void DesignerUi::reset_image_previews() {
  pending_image_resource_.clear();
  preview_.clear_image_samples();
}

}  // namespace plainroot::designer
