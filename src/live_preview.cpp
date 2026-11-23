#include "live_preview.hpp"

#include "designer_ui_helpers.hpp"

#include <algorithm>
#include <utility>

#ifdef DESIGNER_WITH_MARKDOWN
#include <plainroot/ui/mdviewer.h>
#endif

namespace plainroot::designer {

bool LivePreview::initialize(plainroot_ui_context* context, plainroot_ui_widget* parent,
                             plainroot_ui_widget_input_fn input, void* owner) {
  context_ = context;
  input_ = input;
  owner_ = owner;
  host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  return add_child(parent, host_);
}

bool LivePreview::append_node(plainroot_ui_widget* root, const Node& node) {
  const auto size = text_length(node.label);
  switch (node.kind) {
    case Kind::label:
      return add_child(root, label(context_, node.label));
    case Kind::text_field: {
      auto group = own_widget(plainroot_ui_box_create_v1(
          context_, PLAINROOT_UI_AXIS_VERTICAL, 4.0F, 0.0F));
      if (!add_child(group.get(), label(context_, node.label))) return false;
      auto* field = plainroot_ui_text_field_create_v1(
          context_, node.value.data(), text_length(node.value), "", 0,
          maximum_value_bytes, 0.0F, nullptr, nullptr);
      return add_child(group.get(), field) &&
          plainroot_ui_widget_set_accessible_name_v1(field, node.label.data(), size) ==
              PLAINROOT_UI_RESULT_OK && add_child(root, group.release());
    }
    case Kind::toggle:
      return add_child(root, plainroot_ui_switch_create_v1(
          context_, node.label.data(), size, node.checked, 0.0F, nullptr, nullptr));
    case Kind::button:
      return add_child(root, plainroot_ui_button_create_v1(
          context_, node.label.data(), size, 0, nullptr, nullptr));
    case Kind::markdown:
      if (!add_child(root, label(context_, node.label))) return false;
#ifdef DESIGNER_WITH_MARKDOWN
      if (!node.value.empty()) {
        plainroot_ui_widget* markdown = nullptr;
        if (plainroot_ui_mdviewer_create_v1(context_, node.value.data(),
              text_length(node.value), nullptr, &markdown) == PLAINROOT_UI_RESULT_OK)
          return add_child(root, markdown);
      }
      return add_child(root, label(context_, _("Enter sample Markdown in the inspector.")));
#else
      return add_child(root, label(context_, _("Markdown preview is unavailable.")));
#endif
  }
  return false;
}

void LivePreview::set_show_outlines(bool show) {
  show_outlines_ = show;
  for (const auto& item : items_) style_frame(item, false);
}

void LivePreview::set_selection(NodeId id) {
  const auto previous = std::exchange(selected_, id);
  if (previous == id) return;
  for (const auto& item : items_)
    if (item.id == previous || item.id == id) style_frame(item, false);
}

void LivePreview::set_drop_indicator(plainroot_ui_widget* widget, bool active) const {
  const auto item = std::ranges::find(items_, widget, &DesignWidget::widget);
  if (item != items_.end()) style_frame(*item, active);
}

void LivePreview::style_frame(const DesignWidget& item, bool dropping) const {
  const std::string_view classes = dropping ? "drop-target"
      : item.id == selected_ ? "widget-selected"
      : show_outlines_ ? "widget-outline" : "";
  (void)plainroot_ui_widget_set_style_classes_v1(item.widget, classes.data(), text_length(classes));
}

bool LivePreview::update(const Document& design) {
  auto next = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F));
  if (!next) return false;
  std::vector<DesignWidget> items;
  items.reserve(design.nodes.size());
  for (const auto& node : design.nodes) {
    auto frame = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0));
    auto* body = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 4, 0);
    // Keep the preview's native control styling while routing input to the
    // frame, whose only actions select or move the design widget.
    if (!add_child(frame.get(), body) ||
        plainroot_ui_widget_set_enabled_v1(body, 0) != PLAINROOT_UI_RESULT_OK ||
        !append_node(body, node) || !name_widget(frame.get(), node.label) ||
        plainroot_ui_widget_set_input_callbacks_v1(frame.get(), input_, nullptr, nullptr, owner_) !=
            PLAINROOT_UI_RESULT_OK)
      return false;
    items.push_back({node.id, frame.get()});
    style_frame(items.back(), false);
    if (!add_child(next.get(), frame.release())) return false;
  }
  if (design.nodes.empty() &&
      !add_child(next.get(), label(context_, _("Add a widget to preview it here."))))
    return false;
  if (!replace_child(host_, content_, next.release())) return false;
  items_ = std::move(items);
  return true;
}

}  // namespace plainroot::designer
