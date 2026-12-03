#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <plainroot/render/canvas.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ranges>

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

bool DesignerUi::select_node(NodeId id) {
  if (id == selection_) return true;
  if (has_property_draft()) {
    update_outline_selection();
    if (blueprint_visible()) (void)plainroot_ui_tree_focus_node_v1(outline_, selection_);
    confirm_property_discard([this, id] {
      if (select_node(id) && blueprint_visible())
        (void)plainroot_ui_tree_focus_node_v1(outline_, id);
    });
    return false;
  }
  if (sheet_ == Sheet::instance) dismiss_sheet(false);
  clear_field_errors(Sheet::instance);
  instance_for_edit_ = 0;
  selection_ = id;
  update_outline_selection();
  refresh_inspector();
  update_menu_state();
  follow_import_selection(id);
  if (workspace_view_ == WorkspaceView::code && !code_review_) (void)show_selected_code_range();
  if (sheet_ == Sheet::problems) show_sheet(Sheet::problems);
  return true;
}

void DesignerUi::select_preview_node(NodeId id, bool focus_actions) {
  if (!find_node(history_.document(), id)) {
    status(_("Edit the source of this component in its partial view."));
    return;
  }
  if (id != selection_ && has_property_draft()) {
    confirm_property_discard([this, id, focus_actions] { select_preview_node(id, focus_actions); });
    return;
  }
  inspect_origin_ = 0;
  action_selection_ = id;
  if (id == selection_) update_component_actions();
  else select_node(id);
  if (focus_actions)
    (void)plainroot_ui_widget_accessibility_perform_action_v1(
        buttons_[static_cast<std::size_t>(Command::inspect)], PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

void DesignerUi::move_node(NodeId id, Insertion position) {
  if (finish_property_edit_first()) return;
  auto document = history_.document();
  if (plainroot::designer::move_node(document, id, position.parent, position.before) &&
      commit_design(std::move(document))) {
    selection_ = id;
    status(refresh() ? _("Widget moved.") : _("Could not update the design view."));
  }
}

DesignerUi::Insertion DesignerUi::insertion_at(const Node& target, Placement placement) const {
  if (placement == Placement::inside) return {target.id, 0};
  if (placement == Placement::before) return {target.parent, target.id};
  const auto siblings = children_of(history_.document(), target.parent);
  const auto next = std::ranges::find(siblings, target.id, &Node::id) + 1;
  return {target.parent, next == siblings.end() ? 0 : (*next)->id};
}

bool DesignerUi::valid_placement(NodeId source, Command command, Insertion position) const {
  if (source) {
    auto candidate = history_.document();
    return plainroot::designer::move_node(candidate, source, position.parent, position.before) &&
        can_commit_design(candidate);
  }
  NodeId selected = 0;
  std::string_view error;
  const auto candidate = plan_widget(command, position, selected, error, true);
  return candidate && can_commit_design(*candidate);
}

bool DesignerUi::build_move_panel(plainroot_ui_widget* parent) {
  move_panel_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0);
  move_name_ = heading(context_, "");
  move_picker_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  return add_child(parent, move_panel_) && add_child(move_panel_, move_name_) &&
      add_child(move_panel_, move_picker_host_) &&
      add_child(move_panel_, button(Command::apply_move, _("Move"), PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL));
}

void DesignerUi::show_move_panel() {
  if (finish_property_edit_first()) return;
  const auto* source = selected_node();
  if (!source || !switch_to_preview()) return;
  const std::string_view caption = _("Move destination");
  auto picker = own_widget(plainroot_ui_dropdown_create_v1(
      context_, caption.data(), text_length(caption), 0, nullptr, nullptr));
  const auto show_error = [this] { status(_("Could not show move destinations.")); };
  if (!name_widget(picker.get(), caption) ||
      plainroot_ui_widget_set_input_callbacks_v1(picker.get(), overlay_input, nullptr, nullptr, this) !=
          PLAINROOT_UI_RESULT_OK) return show_error();

  std::vector<Insertion> destinations;
  const auto add_destination = [&](Insertion position, std::string_view label) {
    const auto index = static_cast<std::int32_t>(destinations.size());
    if (!add_child(picker.get(), plainroot_ui_list_box_option_create_v1(
        context_, label.data(), text_length(label), index, 0))) return false;
    destinations.push_back(position);
    return true;
  };
  const auto& document = history_.document();
  const auto add_children = [&](auto&& self, NodeId parent, const std::string& path) -> bool {
    for (const auto* target : children_of(document, parent)) {
      if (target->id == source->id) continue;
      const auto name = path.empty() ? target->label : path + " / " + target->label;
      const auto add_relative = [&](Placement relation, const char* pattern) {
        const auto position = insertion_at(*target, relation);
        if (!valid_placement(source->id, Command::count, position)) return true;
        std::array<char, maximum_label_bytes * (maximum_layout_depth + 1) + 256> label{};
        std::snprintf(label.data(), label.size(), pattern, name.c_str());
        return add_destination(position, label.data());
      };
      if (!add_relative(Placement::before, _("Before %s")) ||
          (is_layout(target->kind) && !add_relative(Placement::inside, _("Inside %s"))) ||
          !self(self, target->id, name) ||
          !add_relative(Placement::after, _("After %s"))) return false;
    }
    return true;
  };
  if (!add_children(add_children, 0, {}) ||
      (valid_placement(source->id, Command::count, {}) &&
       !add_destination({}, _("At the end of the root layout")))) return show_error();
  if (destinations.empty()) return status(_("No valid destination for this widget."));
  if (plainroot_ui_dropdown_set_value_v1(picker.get(), 0) != PLAINROOT_UI_RESULT_OK ||
      !replace_child(move_picker_host_, move_picker_, picker.release())) return show_error();
  moving_node_ = source->id;
  move_destinations_ = std::move(destinations);
  replace_text(move_name_, source->label);
  show_sheet(Sheet::move);
}

void DesignerUi::apply_move() {
  if (sheet_ != Sheet::move || finish_property_edit_first()) return;
  std::int32_t value = 0;
  std::uint32_t present = 0;
  if (moving_node_ != selection_ ||
      plainroot_ui_dropdown_get_value_v1(move_picker_, &value, &present) != PLAINROOT_UI_RESULT_OK ||
      !present || value < 0 || static_cast<std::size_t>(value) >= move_destinations_.size() ||
      !valid_placement(moving_node_, Command::count, move_destinations_[value]))
    return status(_("This position cannot accept the widget."));
  const auto id = moving_node_;
  const auto position = move_destinations_[value];
  dismiss_sheet(false);
  move_node(id, position);
  if (blueprint_visible()) {
    (void)plainroot_ui_tree_focus_node_v1(outline_, id);
  } else {
    (void)plainroot_ui_widget_accessibility_perform_action_v1(
        edit_menu_.button, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  }
}

std::optional<DesignerUi::Drop> DesignerUi::drop_at(float x, float y) const {
  if (sheet_ != Sheet::closed && contains(sheet_surface_, x, y)) return std::nullopt;
  if (action_selection_ && preview_visible() && contains(component_actions_, x, y)) return std::nullopt;
  const std::vector<DesignWidget>* items = nullptr;
  plainroot_ui_widget* region = nullptr;
  const bool in_outline = blueprint_visible() && contains(outline_scroll_, x, y);
  if (in_outline) {
    items = &outline_items_;
    region = outline_scroll_;
  } else if (preview_visible() && contains(stage_, x, y) && contains(preview_page_, x, y)) {
    items = &preview_.items();
    region = stage_;
  }
  if (!items) return std::nullopt;
  const bool schematic = !in_outline && blueprint_visible();
  const auto schematic_hits = schematic ? blueprint_widgets_at(x, y) : std::vector<NodeId>{};

  const auto& document = history_.document();
  for (const auto& item : *items | std::views::reverse) {
    if (!contains(item.widget, x, y)) continue;
    if (schematic) {
      if (!std::ranges::contains(schematic_hits, item.id)) continue;
    } else {
      plainroot_ui_accessibility_info_v1 info{};
      info.struct_size = sizeof(info);
      if (plainroot_ui_widget_accessibility_v1(item.widget, &info) != PLAINROOT_UI_RESULT_OK ||
          !(info.state & PLAINROOT_UI_WIDGET_STATE_SHOWING)) continue;
    }
    const auto* node = find_node(document, item.id);
    if (!node) continue;
    const auto rectangle = bounds(item.widget);
    const auto* parent = find_node(document, node->parent);
    const bool horizontal = !in_outline && parent &&
        (parent->kind == Kind::row || parent->kind == Kind::centered_row ||
         (parent->kind == Kind::split_pane && split_axis.selected(*parent)->value == PLAINROOT_UI_AXIS_HORIZONTAL));
    const auto rtl = text_direction_ == PLAINROOT_UI_TEXT_RTL;
    const auto fraction = horizontal ? (rtl ? rectangle.x + rectangle.width - x : x - rectangle.x) /
                                           rectangle.width
                                     : (y - rectangle.y) / rectangle.height;
    auto placement = fraction > 0.5F ? Placement::after : Placement::before;
    if (is_layout(node->kind) && fraction >= 0.25F && fraction <= 0.75F)
      placement = Placement::inside;
    const auto position = insertion_at(*node, placement);
    return Drop{position, item.widget, region, node->id, placement, horizontal};
  }
  const auto top = children_of(document, 0);
  auto* last = region;
  if (!top.empty() && !items->empty()) {
    const auto item = std::ranges::find(*items, top.back()->id, &DesignWidget::id);
    if (item != items->end()) last = item->widget;
  }
  return Drop{{}, last, region, 0, Placement::root_end, false};
}

void DesignerUi::set_drop(std::optional<Drop> target) {
  if (target == drag_.drop) return;
  drag_.drop = target;
  const bool valid = target && valid_placement(drag_.node, drag_.command, target->position);
  (void)plainroot_ui_widget_set_visible_v1(drop_marker_, valid);
  if (valid)
    (void)plainroot_ui_widget_set_render_callback_v1(drop_marker_, render_drop_marker, this);
  if (!target) {
    replace_text(status_, _("Drop on the outline or preview."));
    return;
  }
  if (!valid) {
    replace_text(status_, _("This position cannot accept the widget."));
    return;
  }
  const auto* target_node = find_node(history_.document(), target->reference);
  if (!target_node) {
    replace_text(status_, _("Drop at the end."));
    return;
  }
  std::array<char, 384> message{};
  const auto pattern = target->placement == Placement::before ? _("Drop before %s.")
      : target->placement == Placement::inside ? _("Drop inside %s.") : _("Drop after %s.");
  std::snprintf(message.data(), message.size(), pattern, target_node->label.c_str());
  replace_text(status_, message.data());
}

int DesignerUi::render_drop_marker(void* data, const plainroot_ui_rect_v1*,
    const plainroot_ui_theme_v1* theme, plainroot_render_command_list_v2* commands) {
  auto& self = *static_cast<DesignerUi*>(data);
  if (!self.drag_.drop) return 1;
  const auto& target = *self.drag_.drop;
  const auto rect = bounds(target.indicator);
  const auto region = bounds(target.region);
  if (rect.width <= 0 || rect.height <= 0 || region.width <= 0 || region.height <= 0) return 1;
  const auto& value = theme->colors[PLAINROOT_UI_COLOR_FOCUS];
  const plainroot::render::Color color{value[0], value[1], value[2], value[3]};
  plainroot::render::Canvas2D canvas(commands, {region.x, region.y, region.width, region.height});
  const float line = std::min({2.0F, rect.width, rect.height});
  const float right = rect.x + rect.width - line;
  const float bottom = rect.y + rect.height - line;
  if (target.placement == Placement::inside || target.indicator == target.region) {
    return canvas.fill_rect({rect.x, rect.y, rect.width, line}, color) &&
        canvas.fill_rect({rect.x, bottom, rect.width, line}, color) &&
        canvas.fill_rect({rect.x, rect.y, line, rect.height}, color) &&
        canvas.fill_rect({right, rect.y, line, rect.height}, color) && canvas.finish();
  }
  const bool before = target.placement == Placement::before;
  if (target.horizontal) {
    const bool rtl = self.text_direction_ == PLAINROOT_UI_TEXT_RTL;
    return canvas.fill_rect({before != rtl ? rect.x : right, rect.y, line, rect.height}, color) && canvas.finish();
  }
  return canvas.fill_rect({rect.x, before ? rect.y : bottom, rect.width, line}, color) && canvas.finish();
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
  if (self.sheet_ == Sheet::proposal) return PLAINROOT_UI_RESULT_OK;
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
        if (self.finish_property_edit_first()) break;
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
      const bool allowed = target && self.valid_placement(id, command, target->position);
      self.cancel_drag();
      if (id && !preview_id) (void)plainroot_ui_tree_focus_node_v1(self.outline_, id);
      if (allowed) {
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
      if (preview_id != 0 && (event->key == PLAINROOT_UI_KEY_LEFT || event->key == PLAINROOT_UI_KEY_RIGHT ||
                              event->key == PLAINROOT_UI_KEY_UP || event->key == PLAINROOT_UI_KEY_DOWN)) {
        float ratio = 0;
        uint32_t tab = 0;
        if (plainroot_ui_split_pane_get_ratio_v1(widget, &ratio) == PLAINROOT_UI_RESULT_OK ||
            plainroot_ui_tabs_get_active_v1(widget, &tab) == PLAINROOT_UI_RESULT_OK) break;
      }
      return PLAINROOT_UI_RESULT_OK;
    default:
      return PLAINROOT_UI_RESULT_OK;
  }
  *handled = PLAINROOT_UI_EVENT_HANDLED;
  return PLAINROOT_UI_RESULT_OK;
}

}  // namespace plainroot::designer
