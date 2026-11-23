#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <plainroot/ui/content.h>

#include <algorithm>
#include <limits>
#include <utility>

namespace plainroot::designer {

const Node* DesignerUi::selected_node() const {
  const auto& nodes = history_.document().nodes;
  const auto found = std::ranges::find(nodes, selection_, &Node::id);
  return found == nodes.end() ? nullptr : &*found;
}

void DesignerUi::status(std::string_view message) {
  replace_text(status_, message);
  (void)plainroot_ui_context_announce_accessibility_v1(context_, status_, message.data(),
      text_length(message), PLAINROOT_UI_ACCESSIBILITY_ANNOUNCEMENT_POLITE);
  if (window_) (void)plainroot_toolkit_window_request_redraw(window_);
}

bool DesignerUi::refresh_source() {
  const auto& source = show_lua_ ? sources_.lua : sources_.cpp;
  auto code = own_widget(plainroot_ui_code_block_create_v1(context_, source.data(),
      text_length(source), 240.0F, 10, 0.0F));
  if (plainroot_ui_widget_set_text_direction_v1(code.get(), PLAINROOT_UI_TEXT_LTR) !=
      PLAINROOT_UI_RESULT_OK)
    return false;
  return replace_child(code_host_, code_, code.release());
}

bool DesignerUi::refresh() {
  const auto& doc = history_.document();
  auto sources = generate_views(doc);
  if (!sources) return false;
  auto list = own_widget(plainroot_ui_list_box_create_v1(context_, 2.0F, 0.0F, selected, this));
  if (!list) return false;
  const std::string_view accessible_name = _("Outline");
  (void)plainroot_ui_widget_set_accessible_name_v1(
      list.get(), accessible_name.data(), text_length(accessible_name));
  for (const auto& node : doc.nodes) {
    if (!add_child(list.get(), plainroot_ui_list_box_option_create_v1(context_,
            node.label.data(), text_length(node.label), node.id, 0.0F)))
      return false;
  }
  if (doc.nodes.empty()) {
    if (!replace_child(outline_host_, outline_, label(context_, _("No widgets yet."))))
      return false;
    selection_ = 0;
  } else {
    if (!replace_child(outline_host_, outline_, list.release())) return false;
    if (!selected_node()) selection_ = doc.nodes.front().id;
    updating_outline_ = true;
    (void)plainroot_ui_list_box_set_value_v1(outline_, selection_);
    updating_outline_ = false;
  }

  if (!preview_.update(doc)) return false;
  sources_ = std::move(*sources);
  if (!refresh_source()) return false;
  refresh_inspector();
  (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(Command::undo)],
                                         history_.can_undo());
  (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(Command::redo)],
                                         history_.can_redo());
  return true;
}

void DesignerUi::refresh_inspector() {
  const Node* node = selected_node();
  (void)plainroot_ui_widget_set_visible_v1(properties_, node != nullptr);
  const auto enable = [this](Command command, bool enabled) {
    (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(command)], enabled);
  };
  const auto& nodes = history_.document().nodes;
  enable(Command::move_up, node && node->id != nodes.front().id);
  enable(Command::move_down, node && node->id != nodes.back().id);
  enable(Command::remove, node != nullptr);
  if (!node) return;

  replace_text(caption_.input, node->label);
  (void)plainroot_ui_widget_set_visible_v1(sample_.group, node->kind == Kind::text_field);
  (void)plainroot_ui_widget_set_visible_v1(markdown_.group, node->kind == Kind::markdown);
  (void)plainroot_ui_widget_set_visible_v1(action_name_.group, node->kind == Kind::button);
  (void)plainroot_ui_widget_set_visible_v1(checked_, node->kind == Kind::toggle);
  switch (node->kind) {
    case Kind::text_field: replace_text(sample_.input, node->value); break;
    case Kind::markdown: replace_text(markdown_.input, node->value); break;
    case Kind::button: replace_text(action_name_.input, node->action); break;
    case Kind::toggle: (void)plainroot_ui_switch_set_checked_v1(checked_, node->checked); break;
    case Kind::label: break;
  }
}

void DesignerUi::add(Kind kind, std::string caption, std::string value, std::string action) {
  auto document = history_.document();
  if (document.nodes.size() == maximum_nodes ||
      document.next_id == std::numeric_limits<NodeId>::max()) {
    status(_("The design has reached its widget limit."));
    return;
  }
  const NodeId id = document.next_id++;
  document.nodes.push_back({id, kind, std::move(caption), std::move(value), std::move(action), false});
  if (!history_.commit(std::move(document))) return;
  selection_ = id;
  status(refresh() ? _("Widget added.") : _("Could not update the design view."));
}

void DesignerUi::apply() {
  auto document = history_.document();
  const auto node = std::ranges::find(document.nodes, selection_, &Node::id);
  if (node == document.nodes.end()) return;
  node->label = field_text(caption_.input);
  switch (node->kind) {
    case Kind::text_field: node->value = field_text(sample_.input); break;
    case Kind::markdown: node->value = field_text(markdown_.input); break;
    case Kind::button: node->action = field_text(action_name_.input); break;
    case Kind::toggle: {
      std::uint32_t checked = 0;
      if (plainroot_ui_switch_get_checked_v1(checked_, &checked) != PLAINROOT_UI_RESULT_OK)
        return;
      node->checked = checked != 0;
      break;
    }
    case Kind::label: break;
  }
  if (!encode_document(document)) {
    status(_("Enter a widget label and a valid action ID where required."));
    return;
  }
  if (history_.commit(std::move(document)))
    status(refresh() ? _("Properties applied.") : _("Could not update the design view."));
}

void DesignerUi::edit_order(Command command) {
  auto document = history_.document();
  auto node = std::ranges::find(document.nodes, selection_, &Node::id);
  if (node == document.nodes.end()) return;
  if (command == Command::remove) {
    document.nodes.erase(node);
  } else if (command == Command::move_up && node != document.nodes.begin()) {
    std::iter_swap(node - 1, node);
  } else if (command == Command::move_down && node + 1 != document.nodes.end()) {
    std::iter_swap(node, node + 1);
  } else {
    return;
  }
  if (history_.commit(std::move(document)))
    status(refresh() ? _("Outline updated.") : _("Could not update the design view."));
}

void DesignerUi::run(Command command) {
  switch (command) {
    case Command::new_document:
      if (dirty()) confirm_discard(command);
      else new_document();
      break;
    case Command::open:
      if (dirty()) confirm_discard(command);
      else choose(Chooser::open);
      break;
    case Command::save:
      if (path_.empty()) choose(Chooser::save);
      else save_to(path_, true);
      break;
    case Command::save_as: choose(Chooser::save); break;
    case Command::undo:
    case Command::redo:
      if (command == Command::undo ? history_.undo() : history_.redo())
        status(refresh() ? _("Design updated.") : _("Could not update the design view."));
      break;
    case Command::add_label: add(Kind::label, _("Label")); break;
    case Command::add_field: add(Kind::text_field, _("Text field")); break;
    case Command::add_switch: add(Kind::toggle, _("Switch")); break;
    case Command::add_button: add(Kind::button, _("Apply"), {}, "form.apply"); break;
    case Command::add_markdown: add(Kind::markdown, _("Markdown"), _("**Sample text**")); break;
    case Command::move_up:
    case Command::move_down:
    case Command::remove: edit_order(command); break;
    case Command::apply: apply(); break;
    case Command::export_source: choose(show_lua_ ? Chooser::lua : Chooser::cpp); break;
    case Command::close:
    case Command::count: break;
  }
}

void DesignerUi::activated(void* data, plainroot_ui_widget*) {
  auto& action = *static_cast<Action*>(data);
  action.self->run(action.command);
}

void DesignerUi::selected(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  if (self.updating_outline_) return;
  std::int32_t value = 0;
  std::uint32_t has_value = 0;
  if (plainroot_ui_list_box_get_value_v1(widget, &value, &has_value) != PLAINROOT_UI_RESULT_OK)
    return;
  self.selection_ = has_value ? value : 0;
  self.refresh_inspector();
}

void DesignerUi::source_selected(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  std::int32_t value = 0;
  std::uint32_t has_value = 0;
  if (plainroot_ui_button_group_get_value_v1(widget, &value, &has_value) !=
          PLAINROOT_UI_RESULT_OK || !has_value)
    return;
  self.show_lua_ = value == 1;
  if (self.code_host_ && !self.refresh_source()) self.status(_("Could not show generated code."));
}

}  // namespace plainroot::designer
