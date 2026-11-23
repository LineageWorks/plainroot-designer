#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <plainroot/ui/content.h>

#include <algorithm>
#include <filesystem>
#include <limits>
#include <utility>

namespace plainroot::designer {

plainroot_toolkit_result_v1 DesignerUi::set_window(plainroot_toolkit_window* window) {
  window_ = window;
  const auto result = plainroot_toolkit_window_set_resize_callback_v1(window,
      [](void* data, plainroot_toolkit_window*, const plainroot_toolkit_window_state_v1*,
         const plainroot_ui_rect_v1* bounds) {
        static_cast<DesignerUi*>(data)->resize(bounds->width);
      }, this);
  return result == PLAINROOT_TOOLKIT_RESULT_OK ? register_shortcuts() : result;
}

void DesignerUi::resize(float width) {
  const auto layout = width < 720 ? WorkWidth::compact
      : width < 1080 ? WorkWidth::medium : WorkWidth::wide;
  if (work_width_ == layout) return;
  work_width_ = layout;
  update_panes();
}

bool DesignerUi::widgets_visible() const {
  return document_open_ && (work_width_ == WorkWidth::wide ? start_expanded_ : narrow_widgets_);
}

bool DesignerUi::workspace_visible() const {
  return document_open_ && (work_width_ != WorkWidth::compact || !narrow_widgets_);
}

bool DesignerUi::preview_visible() const {
  std::uint32_t page = 0;
  return workspace_visible() &&
      plainroot_ui_view_switcher_get_active_v1(workspace_views_, &page) == PLAINROOT_UI_RESULT_OK &&
      page == static_cast<std::uint32_t>(WorkspaceView::preview);
}

void DesignerUi::update_panes() {
  cancel_drag();
  (void)plainroot_ui_widget_set_visible_v1(work_, document_open_);
  (void)plainroot_ui_widget_set_visible_v1(empty_state_, !document_open_);
  const bool start = widgets_visible();
  const float panel_flex = work_width_ == WorkWidth::compact ? 1.0F : 0.0F;
  (void)plainroot_ui_widget_set_visible_v1(start_panel_, start);
  (void)plainroot_ui_widget_set_flex_v1(start_panel_, panel_flex);
  const bool show_workspace = workspace_visible();
  if (!show_workspace) {
    close_viewport_menus();
    dismiss_sheet(false);
  }
  (void)plainroot_ui_widget_set_flex_v1(workspace_column_, show_workspace ? 1.0F : 0.0F);
  (void)plainroot_ui_widget_set_visible_v1(toolbar_views_, show_workspace);
  (void)plainroot_ui_widget_set_visible_v1(view_modes_, show_workspace);
  (void)plainroot_ui_widget_set_visible_v1(workspace_, show_workspace);
  update_component_actions();
  (void)plainroot_ui_icon_button_set_checked_v1(start_toggle_, start);
}

void DesignerUi::panel_toggled(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  std::uint32_t selected = 0;
  if (plainroot_ui_icon_button_get_checked_v1(widget, &selected) != PLAINROOT_UI_RESULT_OK) return;
  self.set_widgets_visible(selected != 0);
}

void DesignerUi::set_widgets_visible(bool visible) {
  auto& current = work_width_ == WorkWidth::wide ? start_expanded_ : narrow_widgets_;
  if (current == visible) return;
  current = visible;
  update_panes();
}

void DesignerUi::open_palette() {
  if (!document_open_) return;
  set_widgets_visible(true);
  (void)plainroot_ui_widget_accessibility_perform_action_v1(
      palette_search_, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

void DesignerUi::inspect_outline() {
  if (!selected_node()) return;
  if (work_width_ == WorkWidth::compact) set_widgets_visible(false);
  if (!preview_visible()) {
    if (plainroot_ui_button_group_set_value_v1(view_modes_, static_cast<int>(WorkspaceView::preview)) !=
        PLAINROOT_UI_RESULT_OK) return;
    view_selected(this, view_modes_);
  }
  action_selection_ = selection_;
  inspect_origin_ = selection_;
  update_component_actions();
  show_sheet(Sheet::properties);
}

void DesignerUi::focus_inspected_row() {
  const auto row = std::ranges::find(outline_items_, inspect_origin_, &DesignWidget::id);
  inspect_origin_ = 0;
  set_widgets_visible(true);
  if (row != outline_items_.end() && plainroot_ui_widget_accessibility_perform_action_v1(
          row->widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) == PLAINROOT_UI_RESULT_OK)
    return;
  (void)plainroot_ui_widget_accessibility_perform_action_v1(
      start_toggle_, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

void DesignerUi::outlines_changed(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  std::uint32_t selected = 0;
  if (plainroot_ui_chip_get_selected_v1(widget, &selected) != PLAINROOT_UI_RESULT_OK) return;
  self.cancel_drag();
  self.preview_.set_show_outlines(selected != 0);
}

void DesignerUi::view_selected(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  std::int32_t selected = 0;
  std::uint32_t has_value = 0;
  if (plainroot_ui_button_group_get_value_v1(widget, &selected, &has_value) != PLAINROOT_UI_RESULT_OK ||
      !has_value)
    return;
  const auto page = static_cast<std::uint32_t>(selected);
  if (plainroot_ui_view_switcher_set_active_v1(self.workspace_views_, page) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_view_switcher_set_active_v1(self.toolbar_views_, page) != PLAINROOT_UI_RESULT_OK)
    return;
  self.cancel_drag();
  const bool preview = selected == static_cast<int>(WorkspaceView::preview);
  if (!preview) {
    self.close_viewport_menus();
    self.dismiss_sheet(false);
  }
  self.update_component_actions();
}

void DesignerUi::update_title() {
  const std::string file = std::filesystem::path(path_).filename().string();
  const std::string_view title = !document_open_ ? _("Plainroot Designer") :
      file.empty() ? std::string_view(_("Untitled design")) : std::string_view(file);
  (void)plainroot_toolkit_app_bar_set_title_v1(app_bar_.get(), title.data(), text_length(title));
}

const Node* DesignerUi::selected_node() const {
  const auto& nodes = history_.document().nodes;
  const auto found = std::ranges::find(nodes, selection_, &Node::id);
  return found == nodes.end() ? nullptr : &*found;
}

void DesignerUi::status(std::string_view message) {
  status_text_ = message;
  replace_text(status_, message);
  (void)plainroot_ui_context_announce_accessibility_v1(context_, status_, message.data(),
      text_length(message), PLAINROOT_UI_ACCESSIBILITY_ANNOUNCEMENT_POLITE);
  if (window_) (void)plainroot_toolkit_window_request_redraw(window_);
}

bool DesignerUi::refresh_source() {
  const auto& source = show_lua_ ? sources_.lua : sources_.cpp;
  auto code = own_widget(plainroot_ui_code_block_create_v1(context_, source.data(),
      text_length(source), 260.0F, 6, 1.0F));
  if (plainroot_ui_widget_set_text_direction_v1(code.get(), PLAINROOT_UI_TEXT_LTR) !=
      PLAINROOT_UI_RESULT_OK)
    return false;
  return replace_child(code_host_, code_, code.release());
}

bool DesignerUi::refresh() {
  cancel_drag();
  const auto& doc = history_.document();
  auto sources = generate_views(doc);
  if (!sources) return false;
  auto list = own_widget(plainroot_ui_list_box_create_v1(context_, 2.0F, 0.0F, selected, this));
  if (!list) return false;
  const std::string_view accessible_name = _("Outline");
  (void)plainroot_ui_widget_set_accessible_name_v1(
      list.get(), accessible_name.data(), text_length(accessible_name));
  std::vector<DesignWidget> items;
  items.reserve(doc.nodes.size());
  for (const auto& node : doc.nodes) {
    auto* row = plainroot_ui_list_box_option_create_v1(context_, node.label.data(),
        text_length(node.label), node.id, 0);
    if (!add_child(list.get(), row) || plainroot_ui_widget_set_input_callbacks_v1(
            row, drag_input, nullptr, nullptr, this) != PLAINROOT_UI_RESULT_OK)
      return false;
    items.push_back({node.id, row});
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
  outline_items_ = std::move(items);

  if (!preview_.update(doc)) return false;
  (void)plainroot_ui_widget_set_visible_v1(add_first_, doc.nodes.empty());
  sources_ = std::move(*sources);
  if (!refresh_source()) return false;
  update_panes();
  update_title();
  refresh_inspector();
  update_menu_state();
  return true;
}

void DesignerUi::refresh_inspector() {
  const Node* node = selected_node();
  update_component_actions();
  const auto enable = [this](Command command, bool enabled) {
    (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(command)], enabled);
  };
  const auto& nodes = history_.document().nodes;
  enable(Command::move_up, node && node->id != nodes.front().id);
  enable(Command::move_down, node && node->id != nodes.back().id);
  enable(Command::remove, node != nullptr);
  enable(Command::inspect_outline, node != nullptr);
  if (!node) return;

  (void)plainroot_ui_form_field_set_error_v1(caption_.group, "", 0);
  (void)plainroot_ui_form_field_set_error_v1(action_name_.group, "", 0);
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

void DesignerUi::update_component_actions() {
  if (action_selection_ != selection_ || !selected_node()) action_selection_ = 0;
  if (!action_selection_ && sheet_ == Sheet::properties) dismiss_sheet(false);
  preview_.set_selection(selection_);
  const bool visible = action_selection_ && preview_visible();
  const std::string_view clearance = visible ? "sheet-toolbar-clearance" : "";
  (void)plainroot_ui_widget_set_style_classes_v1(sheet_body_padding_, clearance.data(), text_length(clearance));
  (void)plainroot_ui_widget_set_visible_v1(component_actions_, visible);
}

void DesignerUi::add_widget(Command command, std::size_t position) {
  auto document = history_.document();
  if (document.nodes.size() == maximum_nodes ||
      document.next_id == std::numeric_limits<NodeId>::max()) {
    status(_("The design has reached its widget limit."));
    return;
  }
  const NodeId id = document.next_id++;
  Node node;
  node.id = id;
  switch (command) {
    case Command::add_label: node.kind = Kind::label; node.label = _("Label"); break;
    case Command::add_field: node.kind = Kind::text_field; node.label = _("Text field"); break;
    case Command::add_switch: node.kind = Kind::toggle; node.label = _("Switch"); break;
    case Command::add_button:
      node.kind = Kind::button;
      node.label = _("Apply");
      node.action = "form.apply";
      break;
    case Command::add_markdown:
      node.kind = Kind::markdown;
      node.label = _("Markdown");
      node.value = _("**Sample text**");
      break;
    default: return;
  }
  document.nodes.insert(document.nodes.begin() + position, std::move(node));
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
  const std::string_view label_error = valid_label(node->label) ? "" : _("Enter a widget label.");
  const std::string_view action_error = node->kind != Kind::button || valid_action_id(node->action)
      ? "" : _("Use lowercase letters, digits, dots, underscores, or hyphens.");
  (void)plainroot_ui_form_field_set_error_v1(caption_.group, label_error.data(), text_length(label_error));
  (void)plainroot_ui_form_field_set_error_v1(action_name_.group, action_error.data(), text_length(action_error));
  if (!label_error.empty() || !action_error.empty()) {
    const auto first = label_error.empty() ? action_name_.input : caption_.input;
    (void)plainroot_ui_widget_accessibility_perform_action_v1(first, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
    status(label_error.empty() ? action_error : label_error);
    return;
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
      else reset_document(true);
      break;
    case Command::open:
      if (dirty()) confirm_discard(command);
      else choose(Chooser::open);
      break;
    case Command::save:
      if (!document_open_) break;
      if (path_.empty()) choose(Chooser::save);
      else save_to(path_, true);
      break;
    case Command::save_as:
      if (document_open_) choose(Chooser::save);
      break;
    case Command::close_document:
      if (!document_open_) break;
      if (dirty()) confirm_discard(command);
      else reset_document(false);
      break;
    case Command::exit:
      if (window_ && close_requested(this, window_))
        (void)plainroot_toolkit_window_request_close(window_);
      break;
    case Command::about: show_about(); break;
    case Command::undo:
    case Command::redo:
      if (command == Command::undo ? history_.undo() : history_.redo())
        status(refresh() ? _("Design updated.") : _("Could not update the design view."));
      break;
    case Command::add_label:
    case Command::add_field:
    case Command::add_switch:
    case Command::add_button:
    case Command::add_markdown: add_widget(command, history_.document().nodes.size()); break;
    case Command::move_up:
    case Command::move_down:
    case Command::remove: edit_order(command); break;
    case Command::apply: apply(); break;
    case Command::view_settings: show_sheet(Sheet::view_settings); break;
    case Command::inspect:
      if (action_selection_) show_sheet(Sheet::properties);
      break;
    case Command::inspect_outline: inspect_outline(); break;
    case Command::open_palette: open_palette(); break;
    case Command::delete_component:
      if (action_selection_) edit_order(Command::remove);
      break;
    case Command::close_sheet: dismiss_sheet(); break;
    case Command::export_source: choose(show_lua_ ? Chooser::lua : Chooser::cpp); break;
    case Command::apply_viewport: apply_viewport(); break;
    case Command::rotate_viewport:
      landscape_ = !landscape_;
      update_viewport();
      break;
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
  self.select_node(has_value ? value : 0);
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
