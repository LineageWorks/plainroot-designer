#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace plainroot::designer {
namespace {

plainroot_ui_rect_v1 bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 rect{};
  rect.struct_size = sizeof(rect);
  (void)plainroot_ui_widget_visual_bounds_v1(widget, &rect);
  return rect;
}

bool contains(const plainroot_ui_widget* widget, float x, float y) {
  const auto rect = bounds(widget);
  return x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height;
}

NodeId node_for(const std::vector<DesignWidget>& items, const plainroot_ui_widget* widget) {
  const auto item = std::ranges::find(items, widget, &DesignWidget::widget);
  return item == items.end() ? 0 : item->id;
}

}  // namespace

void DesignerUi::select_node(NodeId id) {
  if (id == selection_) return;
  selection_ = id;
  updating_outline_ = true;
  (void)plainroot_ui_list_box_set_value_v1(outline_, id);
  updating_outline_ = false;
  refresh_inspector();
}

void DesignerUi::select_preview_node(NodeId id, bool focus_actions) {
  inspect_origin_ = 0;
  action_selection_ = id;
  if (id == selection_) update_component_actions();
  else select_node(id);
  if (focus_actions)
    (void)plainroot_ui_widget_accessibility_perform_action_v1(
        buttons_[static_cast<std::size_t>(Command::inspect)], PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

void DesignerUi::move_node(NodeId id, std::size_t position) {
  auto document = history_.document();
  const auto source = std::ranges::find(document.nodes, id, &Node::id);
  if (source == document.nodes.end()) return;
  const auto index = static_cast<std::size_t>(source - document.nodes.begin());
  if (position > index) --position;
  if (position == index) return;
  auto node = std::move(*source);
  document.nodes.erase(source);
  document.nodes.insert(document.nodes.begin() + position, std::move(node));
  if (history_.commit(std::move(document))) {
    selection_ = id;
    status(refresh() ? _("Widget moved.") : _("Could not update the design view."));
  }
}

std::optional<DesignerUi::Drop> DesignerUi::drop_at(float x, float y) const {
  if (sheet_ != Sheet::closed && contains(sheet_surface_, x, y)) return std::nullopt;
  if (action_selection_ && preview_visible() && contains(component_actions_, x, y)) return std::nullopt;
  const std::vector<DesignWidget>* items = nullptr;
  plainroot_ui_widget* region = nullptr;
  if (widgets_visible() && contains(start_panel_, x, y) &&
      contains(outline_scroll_, x, y)) {
    items = &outline_items_;
    region = outline_scroll_;
  } else if (preview_visible() && contains(stage_, x, y) && contains(preview_page_, x, y)) {
    items = &preview_.items();
    region = preview_page_;
  }
  if (!items) return std::nullopt;

  for (std::size_t index = 0; index < items->size(); ++index) {
    const auto item = bounds((*items)[index].widget);
    if (y < item.y + item.height * 0.5F)
      return Drop{index, (*items)[index].widget};
  }
  return Drop{items->size(), items->empty() ? region : items->back().widget};
}

void DesignerUi::set_drop(std::optional<Drop> target) {
  if (!target && !drag_.drop) return;
  if (target && drag_.drop && target->position == drag_.drop->position &&
      target->indicator == drag_.drop->indicator)
    return;
  const auto set_indicator = [this](plainroot_ui_widget* widget, bool active) {
    if (node_for(preview_.items(), widget) != 0) {
      preview_.set_drop_indicator(widget, active);
      return;
    }
    const std::string_view classes = widget == preview_page_
        ? (active ? "preview-page drop-target" : "preview-page") : (active ? "drop-target" : "");
    (void)plainroot_ui_widget_set_style_classes_v1(widget, classes.data(), text_length(classes));
  };
  if (drag_.drop) set_indicator(drag_.drop->indicator, false);
  drag_.drop = target;
  if (!target) {
    replace_text(status_, _("Drop on the outline or preview."));
    return;
  }
  set_indicator(target->indicator, true);
  const auto& nodes = history_.document().nodes;
  if (target->position == nodes.size()) {
    replace_text(status_, _("Drop at the end."));
    return;
  }
  std::array<char, 384> message{};
  std::snprintf(message.data(), message.size(), _("Drop before %s."), nodes[target->position].label.c_str());
  replace_text(status_, message.data());
}

void DesignerUi::cancel_drag() {
  if (!drag_.moving && drag_.command == Command::count && drag_.node == 0) return;
  set_drop(std::nullopt);
  drag_ = {};
  replace_text(status_, status_text_);
}

plainroot_ui_result_v1 DesignerUi::drag_input(void* data, plainroot_ui_widget* widget,
    const plainroot_ui_event_v1* event, std::uint8_t* handled) {
  auto& self = *static_cast<DesignerUi*>(data);
  // The native menu handles pointer events above the Designer's custom
  // controls. A popup click must never start or finish a drag behind it.
  if (self.menu_open()) return PLAINROOT_UI_RESULT_OK;
  auto& drag = self.drag_;
  const NodeId preview_id = node_for(self.preview_.items(), widget);
  switch (event->type) {
    case PLAINROOT_UI_EVENT_POINTER_DOWN:
      self.cancel_drag();
      if (const auto button = std::ranges::find(self.buttons_, widget); button != self.buttons_.end())
        drag.command = static_cast<Command>(button - self.buttons_.begin());
      drag.node = preview_id != 0 ? preview_id : node_for(self.outline_items_, widget);
      drag.x = event->x;
      drag.y = event->y;
      break;
    case PLAINROOT_UI_EVENT_POINTER_MOVE:
      if (drag.command == Command::count && drag.node == 0) return PLAINROOT_UI_RESULT_OK;
      if (!drag.moving && std::hypot(event->x - drag.x, event->y - drag.y) >= 6.0F) {
        drag.moving = true;
        replace_text(self.status_, _("Drop on the outline or preview."));
      }
      if (drag.moving) self.set_drop(self.drop_at(event->x, event->y));
      break;
    case PLAINROOT_UI_EVENT_POINTER_UP: {
      if (drag.command == Command::count && drag.node == 0) return PLAINROOT_UI_RESULT_OK;
      const auto command = drag.command;
      const auto id = drag.node;
      const bool moving = drag.moving;
      const auto target = moving ? self.drop_at(event->x, event->y) : std::nullopt;
      self.cancel_drag();
      if (target) {
        if (id) self.move_node(id, target->position);
        else self.add_widget(command, target->position);
      } else if (!moving && contains(widget, event->x, event->y)) {
        if (preview_id) self.select_preview_node(preview_id);
        else if (id) self.select_node(id);
        else self.run(command);
      }
      break;
    }
    case PLAINROOT_UI_EVENT_FOCUS_LOST:
      self.cancel_drag();
      return PLAINROOT_UI_RESULT_OK;
    case PLAINROOT_UI_EVENT_KEY_DOWN:
      if (event->key == PLAINROOT_UI_KEY_ESCAPE && (drag.node || drag.command != Command::count)) {
        self.cancel_drag();
        break;
      }
      if (preview_id != 0 && (event->key == PLAINROOT_UI_KEY_ENTER ||
                              event->key == PLAINROOT_UI_KEY_SPACE)) {
        self.select_preview_node(preview_id, true);
        break;
      }
      if (event->key == PLAINROOT_UI_KEY_ENTER) {
        const auto row = node_for(self.outline_items_, widget);
        if (row) {
          self.select_node(row);
          self.inspect_outline();
          break;
        }
      }
      return PLAINROOT_UI_RESULT_OK;
    default:
      return PLAINROOT_UI_RESULT_OK;
  }
  *handled = PLAINROOT_UI_EVENT_HANDLED;
  return PLAINROOT_UI_RESULT_OK;
}

}  // namespace plainroot::designer
