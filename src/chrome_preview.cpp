#include "live_preview.hpp"

#include "component_appearance.hpp"
#include "designer_ui_helpers.hpp"

#include <plainroot/toolkit/toolkit.h>

#include <algorithm>
#include <memory>

namespace plainroot::designer {

bool LivePreview::register_chrome_widget(const Node& node, plainroot_ui_widget* widget,
                                        std::vector<DesignWidget>& items) {
  if (!name_widget(widget, node.label) ||
      plainroot_ui_widget_set_input_callbacks_v1(widget, input_, nullptr, nullptr, owner_) !=
          PLAINROOT_UI_RESULT_OK) return false;
  items.push_back({node.id, widget, node.parent, node.kind});
  style_frame(items.back(), false);
  return true;
}

bool LivePreview::append_menu_entries(plainroot_ui_widget* parent, const Document& document, NodeId menu,
                                     std::vector<DesignWidget>& items) {
  for (const auto* entry : children_of(document, menu)) {
    const bool separator = entry->kind == Kind::menu_separator;
    const bool submenu = entry->kind == Kind::submenu;
    auto item = own_widget(separator ? plainroot_ui_menu_separator_create_v1(context_, 0)
        : plainroot_ui_menu_item_create_v1(context_, entry->label.data(), text_length(entry->label), 0, nullptr, nullptr));
    if (!register_chrome_widget(*entry, item.get(), items) ||
        (!separator && plainroot_ui_widget_set_enabled_v1(item.get(),
            !entry->disabled && (!submenu || menu_has_commands(document, entry->id))) != PLAINROOT_UI_RESULT_OK) ||
        !add_child(parent, item.release())) return false;
    if (submenu) {
      auto padding = own_widget(plainroot_ui_padding_create_v1(context_, 12, 0, 12, 0, 0));
      auto column = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0));
      if (!append_menu_entries(column.get(), document, entry->id, items) ||
          !add_child(padding.get(), column.release()) || !add_child(parent, padding.release())) return false;
    }
  }
  return true;
}

bool LivePreview::append_menu_details(plainroot_ui_widget* parent, const Document& document, const Node& node,
                                     std::vector<DesignWidget>& items, bool at_end) {
  auto alignment = own_widget(plainroot_ui_alignment_create_v1(context_,
      at_end ? PLAINROOT_UI_ALIGN_END : PLAINROOT_UI_ALIGN_START, PLAINROOT_UI_ALIGN_START, 0));
  auto card = own_widget(plainroot_ui_card_create_v1(context_, PLAINROOT_UI_CARD_ELEVATED, 0));
  if (!alignment || !card ||
      plainroot_ui_widget_set_minimum_size_v1(card.get(), 192, 0) != PLAINROOT_UI_RESULT_OK ||
      (children_of(document, node.id).empty() && !add_child(card.get(), label(context_, _("Empty layout")))) ||
      !append_menu_entries(card.get(), document, node.id, items) ||
      !add_child(alignment.get(), card.release()) ||
      plainroot_ui_widget_set_visible_v1(alignment.get(), 0) != PLAINROOT_UI_RESULT_OK) return false;
  const auto trigger = std::ranges::find(items, node.id, &DesignWidget::id);
  if (trigger == items.end()) return false;
  trigger->menu_details = alignment.get();
  return add_child(parent, alignment.release());
}

bool LivePreview::append_chrome(plainroot_ui_widget* parent, const Document& document, const Node& node,
                               std::vector<DesignWidget>& items, bool carousel) {
  auto column = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, node.flex));
  if (!column) return false;
  if (node.kind == Kind::app_bar) {
    const plainroot_toolkit_app_bar_options_v1 options{
        sizeof(options), node.label.data(), text_length(node.label), nullptr, 0};
    plainroot_toolkit_app_bar* raw = nullptr;
    if (plainroot_toolkit_app_bar_create_v1(context_, &options, &raw) != PLAINROOT_TOOLKIT_RESULT_OK) return false;
    const auto bar = std::unique_ptr<plainroot_toolkit_app_bar, decltype(&plainroot_toolkit_app_bar_destroy)>(
        raw, plainroot_toolkit_app_bar_destroy);
    auto* root = plainroot_toolkit_app_bar_get_widget_v1(raw);
    if (!add_child(column.get(), root) || !register_chrome_widget(node, root, items) ||
        plainroot_ui_widget_set_flex_v1(root, node.flex) != PLAINROOT_UI_RESULT_OK) return false;
    const auto actions = children_of(document, node.id);
    plainroot_toolkit_app_bar_action_v2 leading{};
    std::array<plainroot_toolkit_app_bar_action_v2, 2> trailing{};
    std::uint32_t count = 0;
    for (const auto* action : actions) {
      auto& target = action->id == node.header_action ? leading : trailing[count++];
      target = {sizeof(target), static_cast<std::uint32_t>(action->id), bundled_icon_id(action->icon),
                action->label.data(), text_length(action->label),
                !action->disabled && (action->kind != Kind::menu_button || menu_has_commands(document, action->id)),
                [](void*, plainroot_ui_widget*) {}, nullptr};
    }
    if (plainroot_toolkit_app_bar_set_actions_v2(raw, leading.action_id ? &leading : nullptr, trailing.data(), count) !=
        PLAINROOT_TOOLKIT_RESULT_OK) return false;
    for (const auto* action : actions) {
      auto* widget = plainroot_toolkit_app_bar_get_action_v1(raw, static_cast<std::uint32_t>(action->id));
      if (!register_chrome_widget(*action, widget, items) ||
          (action->kind == Kind::menu_button &&
           !append_menu_details(column.get(), document, *action, items, action->id != node.header_action))) return false;
    }
  } else {
    const auto icon = bundled_icon_id(node.icon);
    auto trigger = own_widget(icon == 0
        ? plainroot_ui_button_create_v1(context_, node.label.data(), text_length(node.label), node.flex, nullptr, nullptr)
        : plainroot_ui_icon_button_create_v1(context_, icon, node.label.data(), text_length(node.label),
              node.flex, nullptr, nullptr));
    if (!register_chrome_widget(node, trigger.get(), items) ||
        plainroot_ui_widget_set_enabled_v1(trigger.get(), menu_has_commands(document, node.id)) != PLAINROOT_UI_RESULT_OK ||
        !add_child(column.get(), trigger.release()) ||
        !append_menu_details(column.get(), document, node, items, false)) return false;
  }
  if (!carousel) return add_child(parent, column.release());
  if (plainroot_ui_carousel_add_slide_v1(parent, column.get()) != PLAINROOT_UI_RESULT_OK) return false;
  (void)column.release();
  return true;
}

}  // namespace plainroot::designer
