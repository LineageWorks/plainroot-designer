#include "live_preview.hpp"

#include "designer_ui_helpers.hpp"

#ifdef DESIGNER_WITH_MARKDOWN
#include <plainroot/ui/mdviewer.h>
#endif

#include <algorithm>
#include <array>
#include <cstdio>

namespace plainroot::designer {

bool LivePreview::initialize(plainroot_ui_context* context, plainroot_ui_widget* parent) {
  context_ = context;
  host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F);
  if (!add_child(parent, host_)) return false;
  output_ = label(context_, _("No preview action yet."), PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  return add_child(parent, output_);
}

void LivePreview::activated(void* data, plainroot_ui_widget* widget) {
  auto& preview = *static_cast<LivePreview*>(data);
  const auto action = std::ranges::find(preview.actions_, widget, &Action::widget);
  if (action == preview.actions_.end()) return;
  std::array<char, 512> message{};
  std::snprintf(message.data(), message.size(), _("Preview action: %s"), action->name.c_str());
  replace_text(preview.output_, message.data());
  (void)plainroot_ui_context_announce_accessibility_v1(preview.context_, preview.output_,
      message.data(), text_length(message.data()), PLAINROOT_UI_ACCESSIBILITY_ANNOUNCEMENT_POLITE);
}

bool LivePreview::append_node(plainroot_ui_widget* root, const Node& node,
                              std::vector<Action>& actions) {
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
    case Kind::button: {
      auto* button = plainroot_ui_button_create_v1(
          context_, node.label.data(), size, 0.0F, activated, this);
      if (!add_child(root, button)) return false;
      actions.push_back({button, node.action});
      return true;
    }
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

bool LivePreview::update(const Document& design) {
  auto next = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F));
  if (!next) return false;
  std::vector<Action> actions;
  for (const auto& node : design.nodes)
    if (!append_node(next.get(), node, actions)) return false;
  if (design.nodes.empty() &&
      !add_child(next.get(), label(context_, _("Add a widget to preview it here."))))
    return false;
  if (!replace_child(host_, content_, next.release())) return false;
  actions_ = std::move(actions);
  replace_text(output_, _("No preview action yet."));
  return true;
}

}  // namespace plainroot::designer
