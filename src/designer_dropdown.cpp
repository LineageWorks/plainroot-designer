#include "designer_ui.hpp"
#include "component_appearance.hpp"
#include "designer_ui_helpers.hpp"

#include <algorithm>
#include <charconv>

namespace plainroot::designer {

bool DesignerUi::build_selection_fields(plainroot_ui_widget* parent) {
  auto section = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0));
  if (!section) return false;
  const auto field = [&](Property& property, std::string_view label) {
    property.group = plainroot_ui_form_field_create_v1(context_, label.data(), text_length(label), nullptr, 0, 4, 0);
    return add_child(section.get(), property.group) && name_widget(property.group, label);
  };
  const std::string_view actions_title = _("Selection options");
  auto actions = own_widget(plainroot_ui_toolbar_create_v1(
      context_, actions_title.data(), text_length(actions_title), 0));
  const std::string_view compact = _("Compact navigation rail");
  compact_drawer_ = plainroot_ui_switch_create_v1(context_, compact.data(), text_length(compact), 0, 0, nullptr, nullptr);
  if (!field(initial_option_, _("Initial option")) || !field(edit_option_, _("Option to edit")) ||
      !add_child(actions.get(), icon_button(Command::add_option, PLAINROOT_UI_ICON_ADD, _("Add option"))) ||
      !add_child(actions.get(), icon_button(Command::remove_option, PLAINROOT_UI_ICON_DELETE, _("Remove option"))) ||
      !add_child(actions.get(), icon_button(Command::move_option_up, PLAINROOT_UI_ICON_ARROW_UP, _("Move option up"))) ||
      !add_child(actions.get(), icon_button(Command::move_option_down, PLAINROOT_UI_ICON_ARROW_DOWN, _("Move option down"))) ||
      !add_child(section.get(), actions.release()) ||
      !add_property(section.get(), option_label_, _("Option label"), maximum_label_bytes) ||
      !add_property(section.get(), option_value_, _("Option value"), 11) ||
      !add_bundled_icon_field(section.get(), option_icon_, _("Option icon")) ||
      !add_property(section.get(), option_route_, _("Route ID"), maximum_project_id_bytes) ||
      !add_child(section.get(), compact_drawer_) ||
      !add_child(section.get(), button(Command::update_option, _("Update option"), PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL)) ||
      plainroot_ui_widget_set_text_direction_v1(option_route_.input, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(option_value_.input, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK)
    return false;

  for (auto* widget : {option_label_.input, option_value_.input, option_route_.input, compact_drawer_,
       buttons_[static_cast<std::size_t>(Command::add_option)],
       buttons_[static_cast<std::size_t>(Command::remove_option)],
       buttons_[static_cast<std::size_t>(Command::move_option_up)],
       buttons_[static_cast<std::size_t>(Command::move_option_down)],
       buttons_[static_cast<std::size_t>(Command::update_option)]})
    if (plainroot_ui_widget_set_input_callbacks_v1(widget, overlay_input, nullptr, nullptr, this) !=
        PLAINROOT_UI_RESULT_OK) return false;
  selection_fields_ = section.get();
  return plainroot_ui_widget_set_visible_v1(section.get(), 0) == PLAINROOT_UI_RESULT_OK &&
      add_child(parent, section.release());
}

void DesignerUi::refresh_selection_fields(const Node& node) {
  const bool selection = has_selection_options(node.kind);
  (void)plainroot_ui_widget_set_visible_v1(selection_fields_, selection);
  if (!selection) return;
  const bool drawer = node.kind == Kind::navigation_drawer;
  (void)plainroot_ui_widget_set_visible_v1(option_icon_.group, supports_option_icons(node.kind));
  (void)plainroot_ui_widget_set_visible_v1(option_value_.group, !drawer);
  (void)plainroot_ui_widget_set_visible_v1(option_route_.group, drawer);
  (void)plainroot_ui_widget_set_visible_v1(compact_drawer_, drawer);
  (void)plainroot_ui_switch_set_checked_v1(compact_drawer_, node.selection.compact);
  selection_draft_ = node.selection;
  edited_option_ = node.selection.initial;
  if (!refresh_option_choices()) status(_("Could not update the design view."));
}

bool DesignerUi::refresh_option_choices() {
  const auto create = [&](std::string_view name, std::int32_t selected) {
    auto control = own_widget(plainroot_ui_dropdown_create_v1(
        context_, name.data(), text_length(name), 0, dropdown_option_selected, this));
    if (!name_widget(control.get(), name) ||
        plainroot_ui_widget_set_input_callbacks_v1(control.get(), overlay_input, nullptr, nullptr, this) !=
            PLAINROOT_UI_RESULT_OK) return own_widget(nullptr);
    for (const auto& option : selection_draft_.options)
      if (!add_child(control.get(), plainroot_ui_list_box_option_create_v1(
            context_, option.label.data(), text_length(option.label), option.value, 0)))
        return own_widget(nullptr);
    if (plainroot_ui_dropdown_set_value_v1(control.get(), selected) != PLAINROOT_UI_RESULT_OK)
      return own_widget(nullptr);
    return control;
  };
  auto initial = create(_("Initial option"), selection_draft_.initial);
  auto edited = create(_("Option to edit"), edited_option_);
  if (!initial || !edited || !replace_child(initial_option_.group, initial_option_.input, initial.release()) ||
      !replace_child(edit_option_.group, edit_option_.input, edited.release())) return false;
  refresh_option_fields();
  return true;
}

bool DesignerUi::refresh_initial_page(const Node& node) {
  const bool tabs = node.kind == Kind::tabs;
  (void)plainroot_ui_widget_set_visible_v1(initial_tab_.group, tabs);
  (void)plainroot_ui_widget_set_visible_v1(initial_page_.group, has_authored_pages(node.kind) && !tabs);
  if (!has_authored_pages(node.kind)) return true;
  return refresh_child_choice(tabs ? initial_tab_ : initial_page_, node, tabs ? _("Initial tab") : _("Initial page"),
                              tabs ? _("First tab") : _("First page"), node.initial_page);
}

bool DesignerUi::refresh_child_choice(Property& field, const Node& node, std::string_view title,
                                      std::string_view fallback, NodeId value, std::optional<Kind> filter) {
  auto dropdown = own_widget(plainroot_ui_dropdown_create_v1(
      context_, title.data(), text_length(title), 0, nullptr, nullptr));
  const auto append = [&](std::string_view caption, NodeId id) {
    return add_child(dropdown.get(), plainroot_ui_list_box_option_create_v1(
        context_, caption.data(), text_length(caption), id, 0));
  };
  if (!name_widget(dropdown.get(), title) || !append(fallback, 0) ||
      plainroot_ui_widget_set_input_callbacks_v1(dropdown.get(), overlay_input, nullptr, nullptr, this) !=
          PLAINROOT_UI_RESULT_OK)
    return false;
  for (const auto* page : children_of(history_.document(), node.id))
    if ((!filter || page->kind == *filter) && !append(page->label, page->id)) return false;
  return plainroot_ui_dropdown_set_value_v1(dropdown.get(), value) == PLAINROOT_UI_RESULT_OK &&
      replace_child(field.group, field.input, dropdown.release());
}

void DesignerUi::refresh_option_fields() {
  const auto& options = selection_draft_.options;
  const auto selected = std::ranges::find(options, edited_option_, &SelectionOption::value);
  if (selected == options.end()) return;
  replace_text(option_label_.input, selected->label);
  replace_text(option_value_.input, std::to_string(selected->value));
  replace_text(option_route_.input, selected->route);
  (void)plainroot_ui_dropdown_set_value_v1(option_icon_.input, bundled_icon_id(selected->icon));
  (void)plainroot_ui_form_field_set_error_v1(option_label_.group, "", 0);
  (void)plainroot_ui_form_field_set_error_v1(option_value_.group, "", 0);
  (void)plainroot_ui_form_field_set_error_v1(option_route_.group, "", 0);
  for (const auto* field : {&option_label_, &option_value_, &option_route_, &option_icon_})
    note_clean_property(*field);
  const auto enable = [&](Command command, bool enabled) {
    (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(command)], enabled);
  };
  enable(Command::add_option, options.size() < maximum_selection_options);
  enable(Command::remove_option, options.size() > 1);
  enable(Command::move_option_up, selected != options.begin());
  enable(Command::move_option_down, selected + 1 != options.end());
}

void DesignerUi::dropdown_option_selected(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  std::int32_t selected = 0;
  std::uint32_t present = 0;
  if (plainroot_ui_dropdown_get_value_v1(widget, &selected, &present) != PLAINROOT_UI_RESULT_OK || !present)
    return;
  if (widget == self.initial_option_.input) {
    self.selection_draft_.initial = selected;
  } else if (widget == self.edit_option_.input && selected != self.edited_option_) {
    auto draft = self.selection_draft_;
    auto edited = self.edited_option_;
    if (!self.read_option_fields(draft, edited)) {
      (void)plainroot_ui_dropdown_set_value_v1(widget, self.edited_option_);
      return;
    }
    self.edited_option_ = selected;
    if (draft == self.selection_draft_) {
      self.refresh_option_fields();
    } else {
      self.selection_draft_ = std::move(draft);
      if (self.refresh_option_choices())
        (void)plainroot_ui_widget_accessibility_perform_action_v1(
            self.edit_option_.input, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
      else
        self.status(_("Could not update the design view."));
    }
  }
}

bool DesignerUi::read_option_fields(SelectionProperties& draft, std::int32_t& selected) {
  const auto option = std::ranges::find(draft.options, selected, &SelectionOption::value);
  if (option == draft.options.end()) return false;
  const auto label = field_text(option_label_.input);
  if (!valid_label(label)) return field_error(option_label_, _("Enter an option label."));
  const auto* node = selected_node();
  const bool drawer = node && node->kind == Kind::navigation_drawer;
  std::int32_t value = selected;
  if (drawer) {
    const auto route = field_text(option_route_.input);
    if (!valid_project_id(route))
      return field_error(option_route_, _("Start with a lowercase letter or underscore. Use lowercase letters, digits, and underscores."));
    if (std::ranges::any_of(draft.options, [&](const auto& peer) {
          return peer.value != selected && peer.route == route;
        })) return field_error(option_route_, _("Each destination needs a unique route ID."));
    if (project_ && std::ranges::none_of(project_->design.views, [&](const auto& view) {
          return view.role == ViewRole::page && view.id == route;
        })) return field_error(option_route_, _("Choose the ID of a page in this application."));
    option->route = route;
  } else {
    const auto text = field_text(option_value_.input);
    if (text.empty()) return field_error(option_value_, _("Enter a 32-bit whole number."));
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size())
      return field_error(option_value_, _("Enter a 32-bit whole number."));
    if (value != selected && std::ranges::find(draft.options, value, &SelectionOption::value) != draft.options.end())
      return field_error(option_value_, _("Each option needs a unique value."));
  }
  if (draft.initial == selected) draft.initial = value;
  option->label = label;
  option->value = value;
  if (node && supports_option_icons(node->kind)) {
    std::int32_t icon = 0;
    std::uint32_t present = 0;
    if (plainroot_ui_dropdown_get_value_v1(option_icon_.input, &icon, &present) == PLAINROOT_UI_RESULT_OK && present) {
      const auto* name = plainroot_ui_icon_name_v1(static_cast<std::uint32_t>(icon));
      option->icon = name ? name : "";
    }
  }
  selected = value;
  return true;
}

void DesignerUi::edit_selection_option(Command command) {
  const auto* node = selected_node();
  if (sheet_ != Sheet::properties || !node || !has_selection_options(node->kind)) return;
  auto draft = selection_draft_;
  auto selected = edited_option_;
  if (command != Command::remove_option && !read_option_fields(draft, selected)) return;
  auto& options = draft.options;
  const auto current = std::ranges::find(options, selected, &SelectionOption::value);
  if (current == options.end()) return;
  switch (command) {
    case Command::add_option: {
      if (options.size() >= maximum_selection_options) return;
      std::int32_t value = 1;
      while (std::ranges::find(options, value, &SelectionOption::value) != options.end()) ++value;
      SelectionOption option{value, _("New option")};
      if (node->kind == Kind::navigation_drawer && project_) {
        const auto& views = project_->design.views;
        const auto next = std::ranges::find_if(views, [&](const auto& view) {
          return view.role == ViewRole::page &&
              std::ranges::find(options, view.id, &SelectionOption::route) == options.end();
        });
        if (next != views.end()) option.route = next->id;
      }
      options.insert(current + 1, std::move(option));
      selected = value;
      break;
    }
    case Command::remove_option: {
      if (options.size() == 1) return;
      const auto following = options.erase(current);
      const auto replacement = (following == options.end() ? options.back() : *following).value;
      if (draft.initial == selected) draft.initial = replacement;
      selected = replacement;
      break;
    }
    case Command::move_option_up:
      if (current == options.begin()) return;
      std::iter_swap(current, current - 1);
      break;
    case Command::move_option_down:
      if (current + 1 == options.end()) return;
      std::iter_swap(current, current + 1);
      break;
    case Command::update_option: break;
    default: return;
  }
  const bool restore_picker_focus = (command == Command::move_option_up && selected == options.front().value) ||
      (command == Command::move_option_down && selected == options.back().value) ||
      (command == Command::remove_option && options.size() == 1);
  selection_draft_ = std::move(draft);
  edited_option_ = selected;
  if (!refresh_option_choices()) {
    status(_("Could not update the design view."));
  } else if (command == Command::add_option) {
    (void)plainroot_ui_widget_accessibility_perform_action_v1(option_label_.input,
        PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  } else if (restore_picker_focus) {
    (void)plainroot_ui_widget_accessibility_perform_action_v1(edit_option_.input,
        PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  }
}

}  // namespace plainroot::designer
