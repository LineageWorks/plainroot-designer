#include "designer_ui.hpp"

#include "builtin_widgets.hpp"
#include "designer_ui_helpers.hpp"

#include <plainroot/ui/content.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <ranges>
#include <utility>

namespace plainroot::designer {

plainroot_toolkit_result_v1 DesignerUi::set_window(plainroot_toolkit_window* window,
                                                   plainroot_toolkit_application* application) {
  window_ = window;
  application_ = application;
  (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(Command::copy_code)],
                                         application != nullptr);
  const auto result = plainroot_toolkit_window_set_resize_callback_v1(window,
      [](void* data, plainroot_toolkit_window*, const plainroot_toolkit_window_state_v1*,
         const plainroot_ui_rect_v1* bounds) {
        static_cast<DesignerUi*>(data)->resize(bounds->width);
      }, this);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) return result;
  (void)plainroot_toolkit_window_set_first_frame_callback_v1(window,
      [](void* data, plainroot_toolkit_window*) {
        static_cast<DesignerUi*>(data)->load_window_icon();
      }, this);
  return register_shortcuts();
}

void DesignerUi::resize(float width) {
  const bool was_split_available = split_fits();
  window_width_ = width;
  const auto layout = width < 720 ? WorkWidth::compact
      : width < 1080 ? WorkWidth::medium : WorkWidth::wide;
  if (work_width_ == layout && was_split_available == split_fits()) return;
  work_width_ = layout;
  if (layout == WorkWidth::compact && (sheet_ == Sheet::properties || sheet_ == Sheet::instance)) narrow_widgets_ = false;
  update_panes();
}

bool DesignerUi::widgets_visible() const {
  return document_open_ && (work_width_ == WorkWidth::wide ? start_expanded_ : narrow_widgets_);
}

bool DesignerUi::workspace_visible() const {
  return document_open_ && (work_width_ != WorkWidth::compact || !narrow_widgets_);
}

bool DesignerUi::preview_visible() const {
  return workspace_visible() && (workspace_view_ != WorkspaceView::code || split_active_);
}

bool DesignerUi::blueprint_visible() const {
  return workspace_visible() && workspace_view_ == WorkspaceView::blueprint;
}

void DesignerUi::update_panes() {
  cancel_drag();
  (void)plainroot_ui_widget_set_visible_v1(work_, document_open_);
  (void)plainroot_ui_widget_set_visible_v1(project_bar_, project_.has_value());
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
  const bool compact = work_width_ == WorkWidth::compact;
  (void)plainroot_ui_widget_set_visible_v1(view_switcher_, show_workspace);
  (void)plainroot_ui_widget_set_visible_v1(view_modes_, show_workspace && !compact);
  (void)plainroot_ui_widget_set_visible_v1(compact_view_modes_, show_workspace && compact);
  (void)plainroot_ui_widget_set_visible_v1(undo_action_, !compact);
  (void)plainroot_ui_widget_set_visible_v1(redo_action_, !compact);
  (void)plainroot_ui_widget_set_visible_v1(buttons_[static_cast<std::size_t>(Command::show_problems)], show_workspace);
  (void)plainroot_ui_widget_set_visible_v1(workspace_, show_workspace);
  update_workspace_views();
  update_component_actions();
  (void)plainroot_ui_icon_button_set_checked_v1(start_toggle_, start);
}

void DesignerUi::panel_toggled(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  if (!self.document_open_) return;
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

bool DesignerUi::switch_to_preview() {
  if (work_width_ == WorkWidth::compact) set_widgets_visible(false);
  if (preview_visible()) return true;
  select_workspace_view(WorkspaceView::preview);
  return preview_visible();
}

void DesignerUi::inspect_outline() {
  if (find_instance(selection_)) {
    inspect_instance();
    return;
  }
  if (!selected_node() || !switch_to_preview()) return;
  action_selection_ = selection_;
  inspect_origin_ = selection_;
  update_component_actions();
  show_sheet(Sheet::properties);
}

void DesignerUi::reveal_outline() {
  if (!selected_node() && !find_instance(selection_)) return;
  if (work_width_ == WorkWidth::compact) set_widgets_visible(false);
  select_workspace_view(WorkspaceView::blueprint);
  update_outline_selection();
  (void)plainroot_ui_tree_focus_node_v1(outline_, selection_);
}

void DesignerUi::focus_inspected_row() {
  const NodeId id = std::exchange(inspect_origin_, 0);
  if (blueprint_visible() && plainroot_ui_tree_focus_node_v1(outline_, id) == PLAINROOT_UI_RESULT_OK)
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
  self.select_workspace_view(static_cast<WorkspaceView>(selected));
}

void DesignerUi::compact_view_selected(void* data, plainroot_ui_widget* widget) {
  std::int32_t selected = 0;
  std::uint32_t has_value = 0;
  if (plainroot_ui_dropdown_get_value_v1(widget, &selected, &has_value) == PLAINROOT_UI_RESULT_OK && has_value)
    static_cast<DesignerUi*>(data)->select_workspace_view(static_cast<WorkspaceView>(selected));
}

void DesignerUi::select_workspace_view(WorkspaceView view) {
  if (workspace_view_ == view) return;
  const bool entered_code = view == WorkspaceView::code;
  workspace_view_ = view;
  (void)plainroot_ui_button_group_set_value_v1(view_modes_, static_cast<std::int32_t>(view));
  (void)plainroot_ui_dropdown_set_value_v1(compact_view_modes_, static_cast<std::int32_t>(view));
  cancel_drag();
  const bool blueprint = view == WorkspaceView::blueprint;
  constexpr std::string_view preview_style = "preview-page";
  constexpr std::string_view blueprint_style = "preview-page blueprint-layout";
  const auto page_style = blueprint ? blueprint_style : preview_style;
  (void)plainroot_ui_widget_set_style_classes_v1(preview_page_, page_style.data(), text_length(page_style));
  const std::string_view description = blueprint ? _("Blueprint canvas") : "";
  (void)plainroot_ui_widget_set_accessible_description_v1(stage_, description.data(), text_length(description));
  (void)plainroot_ui_widget_set_render_callback_v1(stage_, blueprint ? render_blueprint : nullptr, this);
  (void)plainroot_ui_widget_set_visible_v1(blueprint_outline_, blueprint);
  preview_.set_blueprint(blueprint);
  if (entered_code) {
    close_viewport_menus();
    dismiss_sheet(false);
  } else if (view != WorkspaceView::code) close_code_review(false);
  update_workspace_views();
  if (entered_code)
    (void)show_selected_code_range();
  update_component_actions();
}

void DesignerUi::update_title() {
  const std::string file = std::filesystem::path(path_).filename().string();
  const std::string_view title = !document_open_ ? _("Plainroot Designer") :
      file.empty() ? std::string_view(_("Untitled design")) : std::string_view(file);
  (void)plainroot_toolkit_app_bar_set_title_v1(app_bar_.get(), title.data(), text_length(title));
}

const Node* DesignerUi::selected_node() const {
  return find_node(history_.document(), selection_);
}

const ViewInstance* DesignerUi::find_instance(NodeId id) const {
  if (!project_) return nullptr;
  const auto& instances = project_->design.views[project_->current_view].instances;
  const auto instance = std::ranges::find(instances, id, &ViewInstance::id);
  return instance == instances.end() ? nullptr : &*instance;
}

void DesignerUi::status(std::string_view message) {
  status_text_ = message;
  replace_text(status_, message);
  (void)plainroot_ui_context_announce_accessibility_v1(context_, status_, message.data(),
      text_length(message), PLAINROOT_UI_ACCESSIBILITY_ANNOUNCEMENT_POLITE);
  if (window_) (void)plainroot_toolkit_window_request_redraw(window_);
}

const std::vector<NodeSourceRange>& DesignerUi::code_ranges() const {
  return show_lua_ ? sources_.lua_ranges : sources_.cpp_ranges;
}

bool DesignerUi::show_selected_code_range() {
  const auto& ranges = code_ranges();
  const auto range = std::ranges::find(ranges, selection_, &NodeSourceRange::node);
  return range != ranges.end() &&
      plainroot_ui_code_block_select_range_v1(code_, range->end, range->begin) == PLAINROOT_UI_RESULT_OK;
}

bool DesignerUi::focus_code_pane() {
  plainroot_ui_widget* text = nullptr;
  auto* block = code_review_ ? code_review_block_ : code_;
  float x = 0.0F, y = 0.0F;
  if (plainroot_ui_code_block_get_text_widget_v1(block, &text) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_scroll_area_get_offset_v1(block, &x, &y) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_accessibility_perform_action_v1(text, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) !=
          PLAINROOT_UI_RESULT_OK) return false;
  // The selectable text is taller than its viewport. Focusing it must keep the source position.
  (void)plainroot_ui_scroll_area_set_offset_v1(block, x, y);
  return true;
}

void DesignerUi::show_widget_code() {
  select_workspace_view(WorkspaceView::code);
  (void)focus_code_pane();
}

void DesignerUi::reveal_code_widget() {
  std::size_t anchor = 0;
  std::size_t cursor = 0;
  if (plainroot_ui_code_block_get_selection_v1(code_, &anchor, &cursor) != PLAINROOT_UI_RESULT_OK) return;
  const auto* range = find_source_node(code_ranges(), anchor, cursor);
  const auto row = range ? code_outline_nodes_.find(range->node) : code_outline_nodes_.end();
  if (row == code_outline_nodes_.end()) {
    status(_("Place the cursor in code for a widget in this view."));
    return;
  }
  const auto id = row->second;
  if (id != selection_ && has_property_draft()) {
    confirm_property_discard([this, id] {
      if (select_node(id)) reveal_outline();
    });
    return;
  }
  if (select_node(id)) reveal_outline();
}

bool DesignerUi::refresh() {
  cancel_drag();
  sync_agent_document();
  (void)persist_recovery();
  if (sheet_ == Sheet::proposal || sheet_ == Sheet::move || sheet_ == Sheet::view_removal) dismiss_sheet(false);
  NodeId focused_row = 0;
  plainroot_ui_accessibility_info_v1 focus{};
  focus.struct_size = sizeof(focus);
  if (plainroot_ui_widget_accessibility_v1(outline_, &focus) == PLAINROOT_UI_RESULT_OK &&
      (focus.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED)) {
    for (const auto& item : outline_items_) {
      if (plainroot_ui_widget_accessibility_v1(item.widget, &focus) == PLAINROOT_UI_RESULT_OK &&
          (focus.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED)) {
        focused_row = item.id;
        break;
      }
    }
  }
  const auto& doc = history_.document();
  std::optional<Document> expanded;
  if (project_) {
    auto& view = project_->design.views[project_->current_view];
    view.document = doc;
    expanded = expand_view(project_->design, view);
    if (!expanded) return false;
  }
  const auto& rendered = expanded ? *expanded : doc;
  auto sources = generate_views(rendered);
  if (!sources) return false;
  std::vector<const Node*> outline_nodes;
  std::map<NodeId, NodeId> code_outline_nodes;
  for (const auto& widget : rendered.nodes) {
    const auto* owner = &widget;
    while (owner && !find_node(doc, owner->id) && !find_instance(owner->id))
      owner = find_node(rendered, owner->parent);
    if (!owner) continue;
    code_outline_nodes.emplace(widget.id, owner->id);
    if (owner == &widget) outline_nodes.push_back(&widget);
  }
  std::vector<DesignWidget> items;
  if (outline_nodes.empty()) {
    const bool confirmation = project_ && project_->design.views[project_->current_view].dialog.presentation ==
        DialogPresentation::confirmation;
    if (!replace_child(outline_host_, outline_, label(context_, confirmation
        ? _("Edit confirmation dialogs in Application settings.") : _("No widgets yet.")))) return false;
    selection_ = 0;
  } else {
    const std::string_view name = _("Outline");
    auto tree = own_widget(plainroot_ui_tree_create_v1(context_, name.data(), text_length(name),
                                                       0, outline_event, this));
    if (!tree) return false;
    std::vector<plainroot_ui_tree_node_v1> nodes;
    nodes.reserve(outline_nodes.size());
    for (const auto* widget : outline_nodes) {
      plainroot_ui_tree_node_v1 node{};
      node.struct_size = sizeof(node);
      node.id = widget->id;
      node.parent_id = widget->parent;
      node.sibling_order = nodes.size();
      node.label_utf8 = widget->label.data();
      node.label_length = text_length(widget->label);
      node.enabled = node.visible = node.selectable = 1;
      node.can_have_children = std::ranges::any_of(outline_nodes, [&](const Node* child) {
        return child->parent == widget->id;
      });
      node.expanded = node.can_have_children && !outline_collapsed_.contains(widget->id);
      node.children_state = PLAINROOT_UI_TREE_CHILDREN_LOADED;
      nodes.push_back(node);
    }
    if (plainroot_ui_tree_apply_nodes_v1(tree.get(), nodes.data(), nodes.size()) != PLAINROOT_UI_RESULT_OK)
      return false;
    for (const auto* widget : outline_nodes) {
      auto* item = plainroot_ui_tree_get_item_v1(tree.get(), widget->id);
      if (!find_instance(widget->id) && plainroot_ui_widget_set_input_callbacks_v1(item, drag_input, nullptr, nullptr, this) !=
          PLAINROOT_UI_RESULT_OK) return false;
      items.push_back({widget->id, item});
    }
    if (!replace_child(outline_host_, outline_, tree.release())) return false;
    if (!selected_node() && !find_instance(selection_)) {
      const auto root = std::ranges::find(doc.nodes, 0, &Node::parent);
      selection_ = root == doc.nodes.end() ? outline_nodes.front()->id : root->id;
    }
  }
  outline_items_ = std::move(items);
  update_outline_selection();

  if (!preview_.update(rendered, selection_)) return false;
  (void)plainroot_ui_widget_set_visible_v1(add_first_, rendered.nodes.empty());
  sources_ = std::move(*sources);
  code_outline_nodes_ = std::move(code_outline_nodes);
  refresh_preview_problems(rendered);
  if (!refresh_source()) return false;
  update_panes();
  if (focused_row &&
      plainroot_ui_tree_focus_node_v1(outline_, focused_row) != PLAINROOT_UI_RESULT_OK && selection_)
    (void)plainroot_ui_tree_focus_node_v1(outline_, selection_);
  update_title();
  refresh_inspector();
  update_menu_state();
  if (sheet_ == Sheet::problems) show_sheet(Sheet::problems);
  if (sheet_ == Sheet::instance) {
    const auto* instance = find_instance(selection_);
    if (!instance || !refresh_instance_properties(*instance)) dismiss_sheet(false);
  }
  return true;
}

void DesignerUi::refresh_inspector() {
  const Node* node = selected_node();
  update_component_actions();
  if (node) {
    const bool inside = insertion_for_selection().parent == node->id;
    std::array<char, 384> hint{};
    std::snprintf(hint.data(), hint.size(), inside ? _("Insert into %s") : _("Insert after %s"),
                  node->label.c_str());
    replace_text(insertion_hint_, hint.data());
  } else {
    replace_text(insertion_hint_, _("Insert into the root layout"));
  }
  const auto enable = [this](Command command, bool enabled) {
    (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(command)], enabled);
  };
  const auto siblings = node ? children_of(history_.document(), node->parent) : std::vector<const Node*>{};
  const auto* instance = find_instance(selection_);
  enable(Command::move_up, node && node != siblings.front());
  enable(Command::move_down, node && node != siblings.back());
  const auto* parent = node ? find_node(history_.document(), node->parent) : nullptr;
  enable(Command::remove, instance || (node && (!parent || parent->kind != Kind::form_field)));
  enable(Command::inspect_outline, node != nullptr);
  (void)plainroot_ui_widget_set_visible_v1(buttons_[static_cast<std::size_t>(Command::inspect_outline)], !instance);
  (void)plainroot_ui_widget_set_visible_v1(buttons_[static_cast<std::size_t>(Command::edit_instance)], instance != nullptr);
  enable(Command::show_widget_code, node || instance);
  if (!node) {
    clear_field_errors(Sheet::properties);
    property_widget_ = 0;
    applied_properties_.clear();
    return;
  }
  if (has_property_draft()) {
    if (node->kind == Kind::image)
      (void)plainroot_ui_widget_set_visible_v1(buttons_[static_cast<std::size_t>(Command::clear_image_preview)],
                                             preview_.has_image_sample(node->image_resource));
    return;
  }
  clear_field_errors(Sheet::properties);
  replace_text(property_widget_name_, node->label);

  (void)plainroot_ui_form_field_set_error_v1(caption_.group, "", 0);
  (void)plainroot_ui_form_field_set_error_v1(action_name_.group, "", 0);
  (void)plainroot_ui_form_field_set_error_v1(secondary_action_.group, "", 0);
  (void)plainroot_ui_form_field_set_error_v1(submit_action_.group, "", 0);
  (void)plainroot_ui_form_field_set_error_v1(sample_.group, "", 0);
  replace_text(caption_.input, node->label);
  (void)plainroot_ui_widget_set_visible_v1(sample_.group,
      node->kind == Kind::text_field || node->kind == Kind::validated_text || node->kind == Kind::search_field);
  (void)plainroot_ui_widget_set_visible_v1(multiline_.group,
      node->kind == Kind::paragraph || node->kind == Kind::text_area || node->kind == Kind::code_block);
  (void)plainroot_ui_widget_set_text_direction_v1(multiline_.input,
      node->kind == Kind::code_block ? PLAINROOT_UI_TEXT_LTR : PLAINROOT_UI_TEXT_DIRECTION_INHERIT);
  (void)plainroot_ui_widget_set_visible_v1(placeholder_.group, has_placeholder(node->kind));
  (void)plainroot_ui_widget_set_visible_v1(submit_action_.group, is_field_variant(node->kind));
  if (has_placeholder(node->kind)) replace_text(placeholder_.input, node->placeholder);
  if (is_field_variant(node->kind)) replace_text(submit_action_.input, node->action);
  (void)plainroot_ui_form_field_set_error_v1(multiline_.group, "", 0);
  (void)plainroot_ui_form_field_set_error_v1(placeholder_.group, "", 0);
  (void)plainroot_ui_widget_set_visible_v1(markdown_.group, node->kind == Kind::markdown);
  (void)plainroot_ui_widget_set_visible_v1(action_name_.group, has_primary_action(node->kind));
  if (has_primary_action(node->kind)) replace_text(action_name_.input, node->action);
  const bool split = node->kind == Kind::split_button;
  (void)plainroot_ui_widget_set_visible_v1(secondary_action_.group, split);
  if (split) replace_text(secondary_action_.input, node->secondary_action);
  const bool progress = node->kind == Kind::progress_indicator;
  (void)plainroot_ui_widget_set_visible_v1(checked_, is_boolean(node->kind) || progress);
  if (is_boolean(node->kind) || progress)
    replace_text(checked_, progress ? _("Initially indeterminate")
        : node->kind == Kind::filter_chip ? _("Initially selected")
        : node->kind == Kind::row_selection ? _("Checked in preview")
        : node->kind != Kind::toggle ? _("Initially checked") : _("Initially on"));
  switch (node->kind) {
    case Kind::text_field:
    case Kind::search_field:
    case Kind::validated_text: replace_text(sample_.input, node->value); break;
    case Kind::paragraph:
    case Kind::code_block:
    case Kind::text_area:
      replace_text(multiline_.input, node->value);
      break;
    case Kind::markdown: replace_text(markdown_.input, node->value); break;
    case Kind::progress_indicator: (void)plainroot_ui_switch_set_checked_v1(checked_, node->indeterminate); break;
    case Kind::toggle:
    case Kind::toggle_icon_button:
    case Kind::filter_chip:
    case Kind::checkbox:
    case Kind::row_selection: (void)plainroot_ui_switch_set_checked_v1(checked_, node->checked); break;
    default: break;
  }
  refresh_component_fields(*node);
  property_widget_ = node->id;
  applied_properties_ = read_property_values();
}

void DesignerUi::update_component_actions() {
  if (action_selection_ != selection_ || !selected_node()) action_selection_ = 0;
  if (!action_selection_ && sheet_ == Sheet::properties) dismiss_sheet(false);
  preview_.set_selection(selection_);
  update_responsive_indicator();
  const bool visible = action_selection_ && !responsive_selection_hidden_ && preview_visible() &&
      sheet_ != Sheet::import_report && sheet_ != Sheet::proposal;
  const std::string_view clearance = visible ? "sheet-toolbar-clearance" : "";
  (void)plainroot_ui_widget_set_style_classes_v1(sheet_body_padding_, clearance.data(), text_length(clearance));
  (void)plainroot_ui_widget_set_visible_v1(component_actions_, visible);
}

DesignerUi::Insertion DesignerUi::insertion_for_selection() const {
  const auto* node = selected_node();
  if (!node) return {};
  const auto& document = history_.document();
  if (is_layout(node->kind) && children_of(document, node->id).size() < child_limit(node->kind))
    return {node->id, 0};
  const auto siblings = children_of(document, node->parent);
  const auto next = std::ranges::find(siblings, node) + 1;
  return {node->parent, next == siblings.end() ? 0 : (*next)->id};
}

std::optional<Document> DesignerUi::plan_widget(Command command, Insertion position,
                                                 NodeId& selected, std::string_view& error, bool exact) const {
  auto document = history_.document();
  document.next_id = next_node_id();
  if (document.nodes.size() == maximum_nodes ||
      document.next_id == std::numeric_limits<NodeId>::max()) {
    error = _("The design has reached its widget limit.");
    return std::nullopt;
  }
  const NodeId id = document.next_id++;
  Node node;
  node.id = id;
  node.parent = position.parent;
  const auto* target = find_node(document, position.parent);
  switch (command) {
    case Command::add_label: node.kind = Kind::label; node.label = _("Label"); break;
    case Command::add_paragraph:
      node.kind = Kind::paragraph;
      node.label = _("Paragraph");
      node.value = _("Paragraph text");
      break;
    case Command::add_code_block:
      node.kind = Kind::code_block;
      node.label = _("Code block");
      node.value = "return 0;";
      break;
    case Command::add_progress_indicator:
      node.kind = Kind::progress_indicator;
      node.label = _("Progress indicator");
      node.progress_percent = 35;
      break;
    case Command::add_field: node.kind = Kind::text_field; node.label = _("Text field"); break;
    case Command::add_text_area: node.kind = Kind::text_area; node.label = _("Text area"); break;
    case Command::add_search_field: node.kind = Kind::search_field; node.label = _("Search field"); break;
    case Command::add_password_field: node.kind = Kind::password_field; node.label = _("Password field"); break;
    case Command::add_dropdown: node.kind = Kind::dropdown; node.label = _("Dropdown"); break;
    case Command::add_radio_group: node.kind = Kind::radio_group; node.label = _("Radio group"); break;
    case Command::add_list_box: node.kind = Kind::list_box; node.label = _("List box"); break;
    case Command::add_button_group: node.kind = Kind::button_group; node.label = _("Button group"); break;
    case Command::add_app_bar:
      node.kind = Kind::app_bar;
      node.label = _("App bar");
      break;
    case Command::add_app_bar_action:
      if (!target || target->kind != Kind::app_bar) {
        error = _("Select an app bar to add an action.");
        return std::nullopt;
      }
      node.kind = Kind::app_bar_action;
      node.label = _("App bar action");
      node.action = "view.settings";
      node.icon = "settings";
      break;
    case Command::add_menu_button:
      node.kind = Kind::menu_button;
      node.label = _("Action menu");
      if (target && target->kind == Kind::app_bar) node.icon = "more";
      break;
    case Command::add_menu_item:
    case Command::add_menu_separator:
    case Command::add_submenu:
      if (!target || !is_menu_container(target->kind)) {
        error = _("Select a menu or submenu to add an entry.");
        return std::nullopt;
      }
      if (command == Command::add_submenu && menu_level(document, *target) >= maximum_menu_levels) {
        error = _("Menus can have up to three levels.");
        return std::nullopt;
      }
      if (command == Command::add_menu_item) {
        node.kind = Kind::menu_item;
        node.label = _("Menu item");
        node.action = "menu.choose";
      } else if (command == Command::add_menu_separator) {
        node.kind = Kind::menu_separator;
        node.label = _("Menu separator");
      } else {
        node.kind = Kind::submenu;
        node.label = _("Submenu");
      }
      break;
    case Command::add_navigation_drawer:
      node.kind = Kind::navigation_drawer;
      node.label = _("Navigation drawer");
      node.selection = {{{1, _("Home"), "home", project_ ? project_->design.initial_route : "workspace"}}, 1};
      break;
    case Command::add_switch: node.kind = Kind::toggle; node.label = _("Switch"); break;
    case Command::add_checkbox: node.kind = Kind::checkbox; node.label = _("Checkbox"); break;
    case Command::add_card: node.kind = Kind::card; node.label = _("Card"); break;
    case Command::add_callout: node.kind = Kind::callout; node.label = _("Callout"); break;
    case Command::add_divider: node.kind = Kind::divider; node.label = _("Divider"); break;
    case Command::add_button:
      node.kind = Kind::button;
      node.label = _("Apply");
      node.action = "form.apply";
      break;
    case Command::add_icon_button:
      node.kind = Kind::icon_button;
      node.label = _("Search");
      node.icon = "search";
      node.action = "search.open";
      break;
    case Command::add_toggle_icon_button:
      node.kind = Kind::toggle_icon_button;
      node.label = _("Favorite");
      node.icon = "favorite";
      break;
    case Command::add_fab:
    case Command::add_extended_fab:
      node.kind = command == Command::add_fab ? Kind::fab : Kind::extended_fab;
      node.label = _("Create");
      node.icon = "add";
      node.action = "item.create";
      break;
    case Command::add_assist_chip:
      node.kind = Kind::assist_chip;
      node.label = _("Assist chip");
      node.action = "chip.assist";
      break;
    case Command::add_filter_chip:
      node.kind = Kind::filter_chip;
      node.label = _("Filter chip");
      break;
    case Command::add_suggestion_chip:
      node.kind = Kind::suggestion_chip;
      node.label = _("Suggestion chip");
      node.action = "chip.suggest";
      break;
    case Command::add_input_chip:
      node.kind = Kind::input_chip;
      node.label = _("Input chip");
      node.action = "chip.remove";
      break;
    case Command::add_split_button:
      node.kind = Kind::split_button;
      node.label = _("Split button");
      node.action = "item.create";
      node.secondary_action = "item.options";
      break;
    case Command::add_markdown:
      node.kind = Kind::markdown;
      node.label = builtin_widget(SlotPreview::empty, Kind::markdown).name;
      node.value = _("**Sample text**");
      break;
    case Command::add_row: node.kind = Kind::row; node.label = _("Row"); break;
    case Command::add_column: node.kind = Kind::column; node.label = _("Column"); break;
    case Command::add_list: node.kind = Kind::list; node.label = _("List"); break;
    case Command::add_table:
      node.kind = Kind::table;
      node.label = _("Table");
      node.table.collection = "table_" + std::to_string(id);
      node.table.columns.push_back({"name", _("Name"), 1, _("Sample text")});
      break;
    case Command::add_repeat:
      node.kind = Kind::repeat;
      node.label = _("Repeat");
      node.repeat.collection = "items_" + std::to_string(id);
      break;
    case Command::add_row_selection:
      if (!containing_repeat(document, node)) {
        error = _("Select a repeat template to add row selection.");
        return std::nullopt;
      }
      node.kind = Kind::row_selection;
      node.label = _("Row selection");
      node.model_field = "selected";
      node.action = "items.select";
      break;
    case Command::add_padding: node.kind = Kind::padding; node.label = _("Padding"); break;
    case Command::add_scroll: node.kind = Kind::scroll; node.label = _("Vertical scroll area"); break;
    case Command::add_horizontal_scroll:
      node.kind = Kind::horizontal_scroll; node.label = _("Horizontal scroll area"); break;
    case Command::add_scroll_area:
      node.kind = Kind::scroll_area; node.label = _("Two-axis scroll area"); break;
    case Command::add_grid: node.kind = Kind::adaptive_grid; node.label = _("Adaptive grid"); break;
    case Command::add_fixed_grid: node.kind = Kind::grid; node.label = _("Fixed grid"); break;
    case Command::add_wrap: node.kind = Kind::wrap; node.label = _("Wrap"); break;
    case Command::add_adaptive_box: node.kind = Kind::adaptive_box; node.label = _("Adaptive box"); break;
    case Command::add_alignment: node.kind = Kind::alignment; node.label = _("Alignment"); break;
    case Command::add_centered_row: node.kind = Kind::centered_row; node.label = _("Centered row"); break;
    case Command::add_overlay: node.kind = Kind::overlay; node.label = _("Overlay"); break;
    case Command::add_toolbar: node.kind = Kind::toolbar; node.label = _("Toolbar"); break;
    case Command::add_split_pane: node.kind = Kind::split_pane; node.label = _("Split pane"); break;
    case Command::add_tabs: node.kind = Kind::tabs; node.label = _("Tabs"); break;
    case Command::add_view_switcher: node.kind = Kind::view_switcher; node.label = _("View switcher"); break;
    case Command::add_pagination:
      node.kind = Kind::pagination;
      node.label = _("Pagination");
      node.page_count = 3;
      node.previous_label = _("Previous");
      node.next_label = _("Next");
      break;
    case Command::add_carousel:
      node.kind = Kind::carousel;
      node.label = _("Carousel");
      node.previous_label = _("Previous");
      node.next_label = _("Next");
      break;
    case Command::add_date_picker:
      node.kind = Kind::date_picker;
      node.label = _("Date picker");
      node.value = "2026-01-01";
      break;
    case Command::add_link:
      node.kind = Kind::link;
      node.label = _("Link");
      node.action = "link.open";
      break;
    case Command::add_rich_text:
      node.kind = Kind::rich_text;
      node.label = _("Rich text");
      node.spans.push_back({"span_1", _("Sample text")});
      break;
    case Command::add_image:
      node.kind = Kind::image;
      node.label = _("Image");
      node.image_resource = "image_" + std::to_string(id);
      node.image_width = 240;
      node.image_height = 160;
      break;
    case Command::add_icon:
      node.kind = Kind::icon;
      node.label = _("Icon");
      node.icon = "info";
      break;
    case Command::add_time_picker:
      node.kind = Kind::time_picker;
      node.label = _("Time picker");
      node.value = "09:00";
      node.picker.am_label = _("AM");
      node.picker.pm_label = _("PM");
      node.picker.dial_label = _("Clock");
      node.picker.input_label = _("Keyboard");
      break;
    case Command::add_disclosure: node.kind = Kind::disclosure; node.label = _("Disclosure"); break;
    case Command::add_tab_page:
    case Command::add_list_item: {
      const bool tab_page = command == Command::add_tab_page;
      const auto parent_kind = tab_page ? Kind::tabs : Kind::list;
      const auto* container = find_node(document, position.parent);
      if (exact && (!container || container->kind != parent_kind)) return std::nullopt;
      while (container && container->kind != parent_kind)
        container = find_node(document, container->parent);
      if (!container) {
        error = tab_page ? _("Select a tab group to add a page.") : _("Select a list to add an item.");
        return std::nullopt;
      }
      if (position.parent != container->id) position = {container->id, 0};
      node.kind = tab_page ? Kind::tab_page : Kind::list_item;
      node.label = tab_page ? _("Tab page") : _("List item");
      node.parent = position.parent;
      break;
    }
    case Command::add_responsive: node.kind = Kind::responsive; node.label = _("Responsive view"); break;
    case Command::add_slider: node.kind = Kind::slider; node.label = _("Slider"); break;
    case Command::add_stepper: node.kind = Kind::number_stepper; node.label = _("Number stepper"); break;
    case Command::add_form_field:
      node.kind = Kind::form_field;
      node.label = _("Form field");
      break;
    case Command::add_required_field:
      node.kind = Kind::validated_text;
      node.label = _("Required text field");
      node.required_message = "Enter a value.";
      break;
    case Command::add_slot:
    case Command::add_workspace_tree:
    case Command::add_editor_pane:
    case Command::add_canvas: {
      node.kind = Kind::slot;
      if (command == Command::add_workspace_tree) node.slot_preview = SlotPreview::workspace_tree;
      if (command == Command::add_editor_pane) node.slot_preview = SlotPreview::editor;
      if (command == Command::add_canvas) node.slot_preview = SlotPreview::canvas;
      const auto& descriptor = builtin_widget(node.slot_preview);
      node.label = descriptor.name;
      const auto base = std::string(descriptor.slot_prefix) + "_" + std::to_string(id);
      node.value = base;
      for (unsigned suffix = 2; std::ranges::any_of(document.nodes, [&](const Node& peer) {
             return peer.kind == Kind::slot && peer.value == node.value;
           }); ++suffix)
        node.value = base + '_' + std::to_string(suffix);
      if (node.slot_preview == SlotPreview::editor) node.slot_sample = _("Sample text");
      break;
    }
    default: return std::nullopt;
  }
  if (target && target->kind == Kind::app_bar && is_bar_action(node.kind) &&
      !target->header_action && children_of(document, target->id).size() == 2) {
    error = _("Choose a leading action before adding a third app bar action.");
    return std::nullopt;
  }
  if (has_selection_options(node.kind) && node.selection.options.empty())
    node.selection = {{{1, _("First option")}, {2, _("Second option")}}, 1};
  const bool with_page = node.kind == Kind::tabs;
  const bool with_list_item = node.kind == Kind::list;
  const bool with_repeat_row = node.kind == Kind::repeat;
  const bool with_input = node.kind == Kind::form_field;
  const bool with_slide = node.kind == Kind::carousel;
  if ((with_page || with_input || with_slide || with_list_item || with_repeat_row) &&
      (document.nodes.size() + 2 > maximum_nodes ||
                                    document.next_id == std::numeric_limits<NodeId>::max())) {
    error = _("The design has reached its widget limit.");
    return std::nullopt;
  }
  const auto before = std::ranges::find(document.nodes, position.before, &Node::id);
  const auto inserted = document.nodes.insert(before, std::move(node));
  selected = id;
  if (with_page) {
    selected = document.next_id++;
    document.nodes.insert(inserted + 1, Node{.id = selected, .kind = Kind::tab_page,
        .label = _("Tab page"), .value = {}, .action = {}, .parent = id});
  } else if (with_list_item) {
    selected = document.next_id++;
    document.nodes.insert(inserted + 1, Node{.id = selected, .kind = Kind::list_item,
        .label = _("List item"), .value = {}, .action = {}, .parent = id});
  } else if (with_repeat_row) {
    selected = document.next_id++;
    document.nodes.insert(inserted + 1, Node{.id = selected, .kind = Kind::row,
        .label = _("Row"), .value = {}, .action = {}, .parent = id});
  } else if (with_input) {
    document.nodes.insert(inserted + 1, Node{.id = document.next_id++, .kind = Kind::text_field,
        .label = _("Text field"), .value = {}, .action = {}, .parent = id});
  } else if (with_slide) {
    document.nodes.insert(inserted + 1, Node{.id = document.next_id++, .kind = Kind::column,
        .label = _("Slide"), .value = {}, .action = {}, .parent = id});
  }
  return document;
}

void DesignerUi::add_widget(Command command, Insertion position) {
  if (finish_property_edit_first()) return;
  if (project_ && project_->design.views[project_->current_view].dialog.presentation == DialogPresentation::confirmation) {
    status(_("Edit confirmation dialogs in Application settings."));
    return;
  }
  NodeId selected = 0;
  std::string_view error;
  auto document = plan_widget(command, position, selected, error);
  if (!document || !commit_design(std::move(*document))) {
    status(error.empty() ? _("This layout cannot contain another widget. Choose a different insertion point.") : error);
    return;
  }
  selection_ = selected;
  if (!refresh()) {
    status(_("Could not update the design view."));
    return;
  }
  if (switch_to_preview()) {
    if (blueprint_visible()) {
      (void)plainroot_ui_tree_focus_node_v1(outline_, selection_);
    } else {
      const auto item = std::ranges::find(preview_.items(), selection_, &DesignWidget::id);
      if (item != preview_.items().end())
        (void)plainroot_ui_widget_accessibility_perform_action_v1(item->widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
    }
  }
  status(_("Widget added."));
}

void DesignerUi::apply() {
  auto document = history_.document();
  const auto node = std::ranges::find(document.nodes, selection_, &Node::id);
  if (node == document.nodes.end()) return;
  clear_field_errors(Sheet::properties);
  const bool valid_caption = rename_node(document, node->id, field_text(caption_.input));
  if (has_placeholder(node->kind)) node->placeholder = field_text(placeholder_.input);
  if (is_field_variant(node->kind)) node->action = field_text(submit_action_.input);
  if (has_primary_action(node->kind)) node->action = field_text(action_name_.input);
  switch (node->kind) {
    case Kind::text_field:
    case Kind::search_field:
    case Kind::validated_text: node->value = field_text(sample_.input); break;
    case Kind::paragraph:
    case Kind::code_block:
    case Kind::text_area:
      node->value = field_text(multiline_.input);
      break;
    case Kind::markdown: node->value = field_text(markdown_.input); break;
    case Kind::progress_indicator:
    case Kind::toggle:
    case Kind::toggle_icon_button:
    case Kind::filter_chip:
    case Kind::row_selection:
    case Kind::checkbox: {
      std::uint32_t checked = 0;
      if (plainroot_ui_switch_get_checked_v1(checked_, &checked) != PLAINROOT_UI_RESULT_OK)
        return;
      if (node->kind == Kind::progress_indicator) node->indeterminate = checked != 0;
      else node->checked = checked != 0;
      break;
    }
    default: break;
  }
  const std::string_view label_error = valid_caption ? "" : _("Enter a widget label.");
  const std::string_view action_error = !has_primary_action(node->kind) || valid_action_id(node->action)
      ? "" : _("Use lowercase letters, digits, dots, underscores, or hyphens.");
  set_field_error(caption_, label_error);
  set_field_error(action_name_, action_error);
  if (!label_error.empty() || !action_error.empty()) {
    const auto first = label_error.empty() ? action_name_.input : caption_.input;
    (void)plainroot_ui_widget_accessibility_perform_action_v1(first, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
    status(label_error.empty() ? action_error : label_error);
    return;
  }
  if (node->kind == Kind::split_button) {
    node->secondary_action = field_text(secondary_action_.input);
    if (!valid_action_id(node->secondary_action)) {
      field_error(secondary_action_, _("Use lowercase letters, digits, dots, underscores, or hyphens."));
      return;
    }
    if (node->secondary_action == node->action) {
      field_error(secondary_action_, _("Choose a different secondary action ID."));
      return;
    }
  }
  if (!read_component_fields(document, *node)) return;
  if (!encode_document(document)) {
    show_draft_problem(valid_document(document) ? _("The design exceeds the saved file size limit.")
                                                : _("Could not update the design view."));
    return;
  }
  if (document.nodes == history_.document().nodes) {
    discard_property_draft();
    status(_("Properties applied."));
    return;
  }
  if (commit_design(std::move(document))) {
    status(refresh() ? _("Properties applied.") : _("Could not update the design view."));
  }
}

void DesignerUi::edit_order(Command command) {
  if (finish_property_edit_first()) return;
  if (const auto* instance = find_instance(selection_); command == Command::remove && instance) {
    remove_view_instance(*instance);
    return;
  }
  auto document = history_.document();
  const auto* node = find_node(document, selection_);
  if (!node) return;
  const auto siblings = children_of(document, node->parent);
  const auto position = std::ranges::find(siblings, node);
  if (command == Command::remove) {
    const auto* parent = find_node(document, node->parent);
    if (parent && parent->kind == Kind::form_field) {
      status(_("Change the input type in the form field inspector."));
      return;
    }
    remove_subtree(document, node->id);
  } else if (command == Command::move_up && position != siblings.begin()) {
    if (!plainroot::designer::move_node(document, node->id, node->parent, (*(position - 1))->id))
      return;
  } else if (command == Command::move_down && position + 1 != siblings.end()) {
    const auto before = position + 2;
    if (!plainroot::designer::move_node(document, node->id, node->parent,
        before == siblings.end() ? 0 : (*before)->id)) return;
  } else {
    return;
  }
  if (commit_design(std::move(document)))
    status(refresh() ? _("Outline updated.") : _("Could not update the design view."));
}

void DesignerUi::run(Command command) {
  if (cpp_import_selection_ && command != Command::select_cpp_view && command != Command::cancel_cpp_selection) return;
  if (sheet_ == Sheet::proposal && command != Command::accept_proposal &&
      command != Command::reject_proposal && command != Command::close_sheet)
    dismiss_sheet(false);
  switch (command) {
    case Command::new_document:
      if (has_unsaved_changes()) confirm_discard(command);
      else reset_document(true);
      break;
    case Command::open:
      if (has_unsaved_changes()) confirm_discard(command);
      else choose(Chooser::open);
      break;
    case Command::open_settings_example:
      if (has_unsaved_changes()) confirm_discard(command);
      else open_settings_example();
      break;
    case Command::show_recovery: show_recovery(); break;
    case Command::restore_recovery:
    case Command::discard_recovery:
    case Command::close_recovery: choose_recovery(command); break;
    case Command::import_lua_view:
      if (has_unsaved_changes()) confirm_discard(command);
      else choose_import(ImportLanguage::lua);
      break;
    case Command::import_cpp_view:
      if (!cpp_import_available()) status(cpp_import_error(CppImportError::unavailable));
      else if (has_unsaved_changes()) confirm_discard(command);
      else choose_import(ImportLanguage::cpp);
      break;
    case Command::select_cpp_view: finish_cpp_import_choice(true); break;
    case Command::cancel_cpp_selection: finish_cpp_import_choice(false); break;
    case Command::show_import_report: show_import_report(); break;
    case Command::previous_import_result: step_import_result(false); break;
    case Command::next_import_result: step_import_result(true); break;
    case Command::view_import_source: show_import_source(true); break;
    case Command::back_to_import_report: show_import_source(false); break;
    case Command::save_import_copy: if (imported_) choose(Chooser::import_copy); break;
    case Command::save_import_code: if (imported_) choose(Chooser::import_code); break;
    case Command::review_proposal: review_proposal(); break;
    case Command::accept_proposal: decide_proposal(true); break;
    case Command::reject_proposal: decide_proposal(false); break;
    case Command::save:
      if (!document_open_ || finish_property_edit_first()) break;
      if (path_.empty()) choose(Chooser::save);
      else save_to(path_, true);
      break;
    case Command::save_as:
      if (document_open_ && !finish_property_edit_first()) choose(Chooser::save);
      break;
    case Command::close_document:
      if (!document_open_) break;
      if (has_unsaved_changes()) confirm_discard(command);
      else reset_document(false);
      break;
    case Command::exit:
      if (window_ && close_requested(this, window_))
        (void)plainroot_toolkit_window_request_close(window_);
      break;
    case Command::about: show_about(); break;
    case Command::new_application:
      if (has_unsaved_changes()) confirm_discard(command);
      else new_application();
      break;
    case Command::application_settings:
      if (project_ && switch_to_preview()) {
        refresh_project_fields();
        show_sheet(Sheet::application);
      }
      break;
    case Command::export_application: if (project_) choose(Chooser::application); break;
    case Command::preview_confirmation: preview_confirmation(); break;
    case Command::review_remove_view: review_view_removal(); break;
    case Command::back_from_view_removal:
      if (sheet_ == Sheet::view_removal) {
        show_sheet(Sheet::application);
        (void)plainroot_ui_widget_accessibility_perform_action_v1(
            buttons_[static_cast<std::size_t>(Command::review_remove_view)], PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
      }
      break;
    case Command::remove_view: remove_project_view(); break;
    case Command::edit_instance: inspect_instance(); break;
    case Command::apply_instance: apply_instance_properties(); break;
    case Command::discard_instance:
      if (const auto* instance = find_instance(selection_); sheet_ == Sheet::instance && instance &&
          refresh_instance_properties(*instance)) show_sheet(Sheet::instance);
      break;
    case Command::edit_definition: edit_instance_definition(); break;
    case Command::apply_application:
    case Command::set_initial_view:
    case Command::add_page:
    case Command::add_partial:
    case Command::add_dialog:
    case Command::add_parameter:
    case Command::insert_partial:
    case Command::apply_credit:
    case Command::remove_credit:
    case Command::assign_shortcut: edit_project(command); break;
    case Command::undo:
    case Command::redo:
      if (finish_property_edit_first()) break;
      if (project_ ? restore_project(command == Command::undo)
                   : command == Command::undo ? history_.undo() : history_.redo()) {
        property_widget_ = 0;
        status(refresh() ? _("Design updated.") : _("Could not update the design view."));
      }
      break;
    case Command::add_label:
    case Command::add_field:
    case Command::add_switch:
    case Command::add_checkbox:
    case Command::add_card:
    case Command::add_callout:
    case Command::add_divider:
    case Command::add_button:
    case Command::add_icon_button:
    case Command::add_toggle_icon_button:
    case Command::add_fab:
    case Command::add_extended_fab:
    case Command::add_split_button:
    case Command::add_assist_chip:
    case Command::add_filter_chip:
    case Command::add_suggestion_chip:
    case Command::add_input_chip:
    case Command::add_markdown:
    case Command::add_row:
    case Command::add_column:
    case Command::add_padding:
    case Command::add_scroll:
    case Command::add_horizontal_scroll:
    case Command::add_scroll_area:
    case Command::add_fixed_grid:
    case Command::add_wrap:
    case Command::add_adaptive_box:
    case Command::add_alignment:
    case Command::add_centered_row:
    case Command::add_overlay:
    case Command::add_toolbar:
    case Command::add_split_pane:
    case Command::add_tabs:
    case Command::add_tab_page:
    case Command::add_list:
    case Command::add_list_item:
    case Command::add_table:
    case Command::add_repeat:
    case Command::add_row_selection:
    case Command::add_pagination:
    case Command::add_carousel:
    case Command::add_date_picker:
    case Command::add_time_picker:
    case Command::add_link:
    case Command::add_rich_text:
    case Command::add_image:
    case Command::add_icon:
    case Command::add_view_switcher:
    case Command::add_disclosure:
    case Command::add_grid:
    case Command::add_responsive:
    case Command::add_slider:
    case Command::add_stepper:
    case Command::add_required_field:
    case Command::add_form_field:
    case Command::add_slot:
    case Command::add_workspace_tree:
    case Command::add_editor_pane:
    case Command::add_canvas:
    case Command::add_paragraph:
    case Command::add_code_block:
    case Command::add_progress_indicator:
    case Command::add_text_area:
    case Command::add_search_field:
    case Command::add_password_field:
    case Command::add_dropdown:
    case Command::add_radio_group:
    case Command::add_list_box:
    case Command::add_navigation_drawer:
    case Command::add_app_bar:
    case Command::add_app_bar_action:
    case Command::add_menu_button:
    case Command::add_menu_item:
    case Command::add_menu_separator:
    case Command::add_submenu:
    case Command::add_button_group: add_widget(command, insertion_for_selection()); break;
    case Command::add_option:
    case Command::update_option:
    case Command::remove_option:
    case Command::move_option_up:
    case Command::move_option_down: edit_selection_option(command); break;
    case Command::add_span:
    case Command::remove_span:
    case Command::move_span_up:
    case Command::move_span_down: edit_span(command); break;
    case Command::add_table_column:
    case Command::update_table_column:
    case Command::remove_table_column:
    case Command::move_table_column_up:
    case Command::move_table_column_down: edit_table_column(command); break;
    case Command::choose_image_preview: choose_image_preview(); break;
    case Command::clear_image_preview: clear_image_preview(); break;
    case Command::move_widget: show_move_panel(); break;
    case Command::apply_move: apply_move(); break;
    case Command::move_up:
    case Command::move_down:
    case Command::remove: edit_order(command); break;
    case Command::duplicate_widget:
    case Command::wrap_widget: edit_structure(command); break;
    case Command::apply: apply(); break;
    case Command::discard_property_edits: discard_property_draft(); break;
    case Command::view_settings: show_sheet(Sheet::view_settings); break;
    case Command::inspect:
      if (action_selection_) show_sheet(Sheet::properties);
      break;
    case Command::inspect_outline: inspect_outline(); break;
    case Command::reveal_outline: reveal_outline(); break;
    case Command::open_palette: open_palette(); break;
    case Command::delete_component:
      if (action_selection_) edit_order(Command::remove);
      break;
    case Command::close_sheet: dismiss_sheet(); break;
    case Command::show_problems: show_sheet(Sheet::problems); break;
    case Command::export_source: choose(show_lua_ ? Chooser::lua : Chooser::cpp); break;
    case Command::export_blueprint: export_blueprint(); break;
    case Command::copy_code: copy_generated_code(); break;
    case Command::compare_code: choose(show_lua_ ? Chooser::compare_lua : Chooser::compare_cpp); break;
    case Command::close_code_review: close_code_review(); break;
    case Command::replace_code: replace_reviewed_code(); break;
    case Command::show_widget_code: show_widget_code(); break;
    case Command::reveal_code_widget: reveal_code_widget(); break;
    case Command::apply_viewport: apply_viewport(); break;
    case Command::preview_below_breakpoint: preview_breakpoint(true); break;
    case Command::preview_at_breakpoint: preview_breakpoint(false); break;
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

void DesignerUi::update_outline_selection() {
  const auto& document = history_.document();
  std::vector<std::pair<NodeId, std::string_view>> path;
  auto* selected = selected_node();
  if (const auto* instance = find_instance(selection_)) {
    const auto definition = std::ranges::find(project_->design.views, instance->partial, &ApplicationView::id);
    if (definition != project_->design.views.end()) path.emplace_back(instance->id, definition->title);
    selected = find_node(document, instance->parent);
  }
  for (auto* node = selected; node; node = find_node(document, node->parent))
    path.emplace_back(node->id, node->label);
  std::string breadcrumb;
  for (const auto& [id, label] : path | std::views::reverse) {
    if (!breadcrumb.empty()) breadcrumb += " / ";
    breadcrumb += label;
    if (id != selection_ && outline_collapsed_.contains(id))
      (void)plainroot_ui_tree_set_expanded_v1(outline_, id, 1);
  }
  replace_text(outline_path_, breadcrumb);
  (void)plainroot_ui_widget_set_visible_v1(outline_path_, !breadcrumb.empty());
  updating_outline_ = true;
  (void)plainroot_ui_tree_set_selected_v1(outline_, selection_);
  updating_outline_ = false;
}

void DesignerUi::outline_event(void* data, plainroot_ui_widget* tree, const plainroot_ui_tree_event_v1* event) {
  auto& self = *static_cast<DesignerUi*>(data);
  if (tree != self.outline_ || !self.document_open_) return;
  const auto id = static_cast<NodeId>(event->node_id);
  switch (event->kind) {
    case PLAINROOT_UI_TREE_EVENT_SELECTION_CHANGED:
      if (!self.updating_outline_ && event->state) self.select_node(id);
      break;
    case PLAINROOT_UI_TREE_EVENT_NODE_ACTIVATED:
      if (event->source == PLAINROOT_UI_TREE_SOURCE_KEYBOARD ||
          event->source == PLAINROOT_UI_TREE_SOURCE_ACCESSIBILITY) {
        if (self.select_node(id)) self.inspect_outline();
      }
      break;
    case PLAINROOT_UI_TREE_EVENT_EXPANSION_CHANGED:
      if (event->state) {
        self.outline_collapsed_.erase(id);
      } else {
        self.outline_collapsed_.insert(id);
        const auto& document = self.history_.document();
        const auto* instance = self.find_instance(self.selection_);
        const auto* selected = self.selected_node();
        NodeId parent = instance ? instance->parent : selected ? selected->parent : 0;
        for (auto* node = find_node(document, parent); node; node = find_node(document, node->parent)) {
          if (node->id != id) continue;
          self.select_node(id);
          break;
        }
      }
      break;
  }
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
