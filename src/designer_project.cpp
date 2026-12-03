#include "designer_ui.hpp"

#include "component_appearance.hpp"
#include "designer_ui_helpers.hpp"

#include <plainroot/ui/content.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <limits>
#include <set>

namespace plainroot::designer {
namespace {

constexpr std::array<std::string_view, 3> shortcut_scopes{"application", "window", "modal"};
constexpr std::array dialog_presentations{DialogPresentation::host, DialogPresentation::side_sheet,
    DialogPresentation::bottom_sheet, DialogPresentation::confirmation};

std::array<const char*, 3> shortcut_scope_labels() {
  return {_("Application"), _("Window"), _("Modal")};
}

std::string format_shortcut(const std::string& chord) {
  std::uint32_t key = 0, modifiers = 0;
  std::array<char, maximum_shortcut_bytes + 1> text{};
  std::size_t length = 0;
  if (plainroot_toolkit_shortcut_parse_v1(chord.c_str(), &key, &modifiers) != PLAINROOT_TOOLKIT_RESULT_OK ||
      plainroot_toolkit_shortcut_format_v1(key, modifiers, text.data(), text.size(), &length) != PLAINROOT_TOOLKIT_RESULT_OK)
    return {};
  return {text.data(), length};
}

constexpr std::size_t project_history_limit = 64;

NodeId project_next_id(const ApplicationDesign& project) {
  NodeId next = 1;
  for (const auto& view : project.views) {
    next = std::max(next, view.document.next_id);
    for (const auto& reference : view.instances) next = std::max(next, reference.id + 1);
  }
  return next;
}

std::optional<Parameter> parameter_value(std::string_view type, std::string_view value) {
  if (type == "label" || type == "value" || type == "placeholder") return Parameter(std::string(value));
  if (type == "checked") {
    if (value == "true") return Parameter(true);
    if (value == "false") return Parameter(false);
    return std::nullopt;
  }
  if (value.empty()) return std::nullopt;
  unsigned number = 0;
  const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
  if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) return std::nullopt;
  return Parameter(number);
}

std::string view_label(const ApplicationView& view) {
  return view.title + " (" + view.id + ")";
}

bool set_instance_value(plainroot_ui_widget* control, const Parameter& value) {
  if (const auto* checked = std::get_if<bool>(&value))
    return plainroot_ui_switch_set_checked_v1(control, *checked) == PLAINROOT_UI_RESULT_OK;
  if (const auto* text = std::get_if<std::string>(&value)) replace_text(control, *text);
  else replace_text(control, std::to_string(std::get<unsigned>(value)));
  return true;
}

std::vector<std::string> view_removal_references(const ApplicationDesign& application,
                                                 const ApplicationView& target) {
  std::vector<std::string> references;
  const auto add_reference = [&]<typename... Args>(const char* message, Args... args) {
    std::array<char, 2 * maximum_label_bytes + 256> text{};
    std::snprintf(text.data(), text.size(), message, args...);
    references.emplace_back(text.data());
  };
  if (target.id == application.initial_route) {
    references.emplace_back(_("This is the startup page. Choose another startup page first."));
  }
  const auto command = view_action_id(target);
  if (!command.empty()) {
    for (const auto& shortcut : application.shortcuts) {
      if (shortcut.command == command)
        add_reference(_("Shortcut %1$s binds %2$s."), shortcut.chord.c_str(), command.c_str());
    }
  }
  std::set<std::string_view> affected{target.id};
  for (const auto& view : application.views) {
    if (view.id == target.id) continue;
    const auto owner = view_label(view);
    const auto count = references.size();
    if (view.tab_group == target.id) add_reference(_("%s appears as a tab in this destination."), owner.c_str());
    for (const auto& instance : view.instances) {
      if (instance.partial == target.id)
        add_reference(_("Instance %1$d in %2$s"), instance.id, owner.c_str());
    }
    if (!command.empty()) {
      if (view.dialog.confirm_action == command || view.dialog.cancel_action == command)
        add_reference(_("A confirmation button in %s opens this view."), owner.c_str());
      for (const auto& node : view.document.nodes) {
        const bool opens_view = node.action == command || node.secondary_action == command ||
            std::ranges::contains(node.spans, command, &RichSpan::action);
        const bool navigates = target.role == ViewRole::page && node.kind == Kind::navigation_drawer &&
            std::ranges::contains(node.selection.options, target.id, &SelectionOption::route);
        if (opens_view || navigates)
          add_reference(_("Widget %1$d “%2$s” in %3$s"), node.id, node.label.c_str(), owner.c_str());
      }
    }
    if (count != references.size()) affected.insert(view.id);
  }

  // Report pages and dialogs reached through nested reusable views as well as direct uses.
  for (auto count = std::size_t{0}; count != affected.size();) {
    count = affected.size();
    for (const auto& view : application.views) {
      if (affected.contains(view.id) || !std::ranges::any_of(view.instances, [&](const auto& instance) {
            return affected.contains(instance.partial);
          })) continue;
      affected.insert(view.id);
      if (view.role != ViewRole::partial)
        add_reference(_("%s uses this view through a reusable view."), view_label(view).c_str());
    }
  }
  return references;
}

}  // namespace

bool DesignerUi::build_project_settings(plainroot_ui_widget* parent) {
  project_settings_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0);
  if (!add_child(parent, project_settings_)) return false;
  const auto field = [&](Property& property, std::string_view name, unsigned limit, bool identifier = false,
                         bool multiline = false) {
    return add_property(project_settings_, property, name, limit, multiline) &&
        (!identifier || plainroot_ui_widget_set_text_direction_v1(property.input, PLAINROOT_UI_TEXT_LTR) ==
            PLAINROOT_UI_RESULT_OK) &&
        plainroot_ui_widget_set_input_callbacks_v1(property.input, overlay_input, nullptr, nullptr, this) ==
            PLAINROOT_UI_RESULT_OK;
  };
  const auto action = [&](Command command, std::string_view name) {
    auto* control = button(command, name, PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL);
    return add_child(project_settings_, control) && plainroot_ui_widget_set_input_callbacks_v1(
        control, overlay_input, nullptr, nullptr, this) == PLAINROOT_UI_RESULT_OK;
  };
  const std::string_view placement = _("Show as a tab in");
  tab_group_.group = plainroot_ui_form_field_create_v1(context_, placement.data(), text_length(placement),
      nullptr, 0, 4, 0);
  const std::string_view credits = _("About credits");
  credit_picker_.group = plainroot_ui_form_field_create_v1(context_, credits.data(), text_length(credits),
      nullptr, 0, 4, 0);

  return field(app_name_, _("Application name"), maximum_label_bytes) &&
      field(app_id_, _("Application ID"), maximum_application_id_bytes, true) &&
      field(app_version_, _("Application version"), 64, true) &&
      field(app_summary_, _("About summary"), maximum_label_bytes) &&
      field(about_title_, _("About dialog title"), maximum_label_bytes) &&
      field(about_logo_, _("About logo resource ID"), maximum_action_bytes, true) &&
      field(view_title_, _("Current view title"), maximum_label_bytes) &&
      field(current_view_id_, _("Current view ID"), maximum_project_id_bytes, true) &&
      add_bundled_icon_field(project_settings_, destination_icon_, _("Destination icon")) &&
      add_child(project_settings_, tab_group_.group) &&
      build_dialog_presentation() &&
      field(confirmation_message_, _("Confirmation message"), maximum_value_bytes, false, true) &&
      field(confirm_label_, _("Confirm button label"), maximum_label_bytes) &&
      field(confirm_action_, _("Confirm command ID"), maximum_action_bytes, true) &&
      field(cancel_label_, _("Cancel button label"), maximum_label_bytes) &&
      field(cancel_action_, _("Cancel command ID (optional)"), maximum_action_bytes, true) &&
      action(Command::preview_confirmation, _("Preview confirmation")) &&
      action(Command::apply_application, _("Apply application settings")) &&
      action(Command::set_initial_view, _("Use current page at startup")) &&
      action(Command::review_remove_view, _("Review view removal…")) &&
      add_child(project_settings_, heading(context_, _("Add a view"))) &&
      field(new_view_id_, _("View ID"), 48, true) &&
      field(new_view_title_, _("View title"), maximum_label_bytes) &&
      action(Command::add_page, _("Add page")) &&
      action(Command::add_partial, _("Add partial view")) &&
      action(Command::add_dialog, _("Add dialog view")) &&
      add_child(project_settings_, heading(context_, _("Reusable view parameters"))) &&
      field(partial_id_, _("Partial view ID"), 48, true) &&
      field(parameter_id_, _("Parameter ID"), 48, true) &&
      field(parameter_property_, _("Property key"), 48, true) &&
      field(override_value_, _("Parameter override"), maximum_label_bytes) &&
      action(Command::add_parameter, _("Expose property of selected widget")) &&
      action(Command::insert_partial, _("Insert partial view")) &&
      add_child(project_settings_, credit_picker_.group) &&
      field(credit_role_, _("Credit role"), PLAINROOT_TOOLKIT_ABOUT_MAX_CREDIT_ROLE_BYTES) &&
      field(credit_name_, _("Credit name"), maximum_label_bytes) &&
      action(Command::apply_credit, _("Apply credit")) &&
      action(Command::remove_credit, _("Remove credit")) &&
      add_child(project_settings_, heading(context_, _("Shortcut defaults"))) &&
      build_shortcut_choices() &&
      field(shortcut_command_, _("Command ID"), maximum_action_bytes, true) &&
      field(shortcut_chord_, _("Shortcut"), maximum_shortcut_bytes, true) &&
      add_child(project_settings_, label(context_, _("Clear the shortcut to remove this default."))) &&
      action(Command::assign_shortcut, _("Apply shortcut"));
}

bool DesignerUi::build_dialog_presentation() {
  const std::string_view title = _("Dialog presentation");
  dialog_presentation_.group = plainroot_ui_form_field_create_v1(context_, title.data(), text_length(title),
      nullptr, 0, 4, 0);
  if (!add_child(project_settings_, dialog_presentation_.group)) return false;
  auto picker = own_widget(plainroot_ui_dropdown_create_v1(context_, title.data(), text_length(title), 0,
      dialog_presentation_changed, this));
  const std::array<std::string_view, dialog_presentations.size()> choices{
      _("Host default"), _("Side sheet"), _("Bottom sheet"), _("Confirmation dialog")};
  for (std::size_t index = 0; index < choices.size(); ++index) {
    const auto name = choices[index];
    if (!add_child(picker.get(), plainroot_ui_list_box_option_create_v1(context_, name.data(), text_length(name),
        static_cast<std::int32_t>(index), 0))) return false;
  }
  return plainroot_ui_widget_set_input_callbacks_v1(picker.get(), overlay_input, nullptr, nullptr, this) ==
      PLAINROOT_UI_RESULT_OK && replace_child(dialog_presentation_.group, dialog_presentation_.input, picker.release());
}

bool DesignerUi::build_shortcut_choices() {
  const auto field = [&](Property& property, std::string_view name) {
    property.group = plainroot_ui_form_field_create_v1(context_, name.data(), text_length(name), nullptr, 0, 4, 0);
    return add_child(project_settings_, property.group);
  };
  const std::string_view scope = _("Scope");
  if (!field(shortcut_picker_, _("Saved shortcuts")) || !field(shortcut_scope_, scope)) return false;
  auto dropdown = own_widget(plainroot_ui_dropdown_create_v1(context_, scope.data(), text_length(scope), 0, nullptr, nullptr));
  const auto names = shortcut_scope_labels();
  for (std::size_t index = 0; index < names.size(); ++index) {
    const std::string_view name = names[index];
    if (!add_child(dropdown.get(), plainroot_ui_list_box_option_create_v1(context_, name.data(), text_length(name),
        static_cast<std::int32_t>(index), 0))) return false;
  }
  return plainroot_ui_widget_set_input_callbacks_v1(dropdown.get(), overlay_input, nullptr, nullptr, this) ==
      PLAINROOT_UI_RESULT_OK && plainroot_ui_dropdown_set_value_v1(dropdown.get(), 0) == PLAINROOT_UI_RESULT_OK &&
      replace_child(shortcut_scope_.group, shortcut_scope_.input, dropdown.release());
}

bool DesignerUi::build_view_removal(plainroot_ui_widget* parent) {
  view_removal_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0);
  view_removal_details_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  auto* back = button(Command::back_from_view_removal, _("Back to application settings"));
  auto* remove = button(Command::remove_view, _("Remove view"), PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL);
  return add_child(parent, view_removal_) && add_child(view_removal_, back) &&
      add_child(view_removal_, view_removal_details_) && add_child(view_removal_, remove) &&
      plainroot_ui_widget_set_input_callbacks_v1(back, overlay_input, nullptr, nullptr, this) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_input_callbacks_v1(remove, overlay_input, nullptr, nullptr, this) ==
          PLAINROOT_UI_RESULT_OK;
}

void DesignerUi::review_view_removal() {
  if (!project_ || sheet_ != Sheet::application || finish_property_edit_first()) return;
  const auto& design = project_->design;
  const auto& view = design.views[project_->current_view];
  const auto references = view_removal_references(design, view);
  auto report = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0));
  const auto add_text = [&](std::string_view text, std::uint32_t decorations = 0) {
    auto* description = plainroot_ui_rich_text_create_v1(context_, 0, 0);
    return add_child(report.get(), description) && plainroot_ui_rich_text_append_v1(description,
        text.data(), text_length(text), PLAINROOT_UI_COLOR_ON_SURFACE_V3, decorations, nullptr, 0,
        nullptr, nullptr) == PLAINROOT_UI_RESULT_OK && plainroot_ui_widget_set_input_callbacks_v1(
            description, overlay_input, nullptr, nullptr, this) == PLAINROOT_UI_RESULT_OK;
  };
  if (!add_text(view_label(view), PLAINROOT_UI_RICH_TEXT_BOLD) ||
      !add_text(references.empty() ? _("You can undo the removal.") :
          _("Resolve these references before removing the view."))) return;
  for (const auto& reference : references)
    if (!add_text(reference)) return;
  if (!replace_child(view_removal_details_, view_removal_report_, report.release())) return;
  (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(Command::remove_view)], references.empty());
  show_sheet(Sheet::view_removal);
}

void DesignerUi::remove_project_view() {
  if (!project_ || sheet_ != Sheet::view_removal || finish_property_edit_first()) return;
  auto next = project_->design;
  const auto view = next.views.begin() + project_->current_view;
  if (!view_removal_references(next, *view).empty()) return;
  next.views.erase(view);
  if (!commit_project(std::move(next))) return;
  (void)refresh_project_picker();
  refresh_project_fields();
  const bool refreshed = refresh();
  show_sheet(Sheet::application);
  status(refreshed ? _("View removed.") : _("Could not update the design view."));
}

void DesignerUi::remove_view_instance(const ViewInstance& occurrence) {
  const NodeId parent = occurrence.parent;
  auto next = project_->design;
  auto& instances = next.views[project_->current_view].instances;
  std::erase_if(instances, [id = occurrence.id](const ViewInstance& instance) { return instance.id == id; });
  if (commit_project(std::move(next))) {
    selection_ = parent;
    status(refresh() ? _("Instance removed.") : _("Could not update the design view."));
  }
}

bool DesignerUi::build_instance_properties(plainroot_ui_widget* parent) {
  instance_panel_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0);
  instance_fields_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  if (!add_child(parent, instance_panel_) || !add_child(instance_panel_, instance_fields_host_)) return false;
  const auto action = [&](Command command, std::string_view name, std::uint32_t style) {
    auto* control = button(command, name, style);
    return add_child(instance_panel_, control) && plainroot_ui_widget_set_input_callbacks_v1(
        control, overlay_input, nullptr, nullptr, this) == PLAINROOT_UI_RESULT_OK;
  };
  return action(Command::apply_instance, _("Apply overrides"), PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL) &&
      action(Command::discard_instance, _("Discard override edits"), PLAINROOT_UI_BUTTON_STYLE_TEXT) &&
      action(Command::edit_definition, _("Edit shared definition"), PLAINROOT_UI_BUTTON_STYLE_TEXT);
}

bool DesignerUi::refresh_instance_properties(const ViewInstance& instance) {
  const auto& views = project_->design.views;
  const auto definition = std::ranges::find(views, instance.partial, &ApplicationView::id);
  if (definition == views.end()) return false;
  auto box = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0));
  std::array<char, maximum_label_bytes + 256> title{};
  const auto name = view_label(*definition);
  std::snprintf(title.data(), title.size(), _("Instance %1$d of %2$s"), instance.id, name.c_str());
  auto* caption = heading(context_, title.data());
  if (!add_child(box.get(), caption) || plainroot_ui_label_set_overflow_tooltip_v1(caption, 1) != PLAINROOT_UI_RESULT_OK)
    return false;
  if (definition->parameters.empty()) {
    auto* description = plainroot_ui_rich_text_create_v1(context_, 0, 0);
    const std::string_view message = _("Expose a property in the shared definition to override it here.");
    if (!add_child(box.get(), description) || plainroot_ui_rich_text_append_v1(description, message.data(),
        text_length(message), PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0, nullptr, 0, nullptr, nullptr) !=
        PLAINROOT_UI_RESULT_OK) return false;
  }
  std::vector<InstanceProperty> fields;
  for (const auto& parameter : definition->parameters) {
    const auto inherited = parameter_default(*definition, parameter);
    if (!inherited) return false;
    auto& field = fields.emplace_back(InstanceProperty{parameter.id, parameter.property, *inherited, nullptr, {}});
    const auto override = instance.overrides.find(parameter.id);
    const bool active = override != instance.overrides.end();
    std::array<char, maximum_project_id_bytes + 128> override_name{};
    std::snprintf(override_name.data(), override_name.size(), _("Override %s"), parameter.id.c_str());
    field.override_switch = plainroot_ui_switch_create_v1(context_, override_name.data(),
        text_length(override_name.data()), active, 0, instance_override_toggled, this);
    if (!add_child(box.get(), field.override_switch)) return false;
    if (std::holds_alternative<bool>(*inherited)) {
      auto* value = plainroot_ui_switch_create_v1(context_, parameter.id.data(), text_length(parameter.id),
          0, 0, nullptr, nullptr);
      if (!add_child(box.get(), value)) return false;
      field.field = {value, value};
    } else {
      const auto* node = find_node(definition->document, parameter.node);
      const bool multiline = parameter.property == "value" &&
          (node->kind == Kind::text_area || node->kind == Kind::paragraph || node->kind == Kind::markdown);
      const unsigned limit = std::holds_alternative<unsigned>(*inherited) ? 16 :
          parameter.property == "value" ? maximum_value_bytes : maximum_label_bytes;
      if (!add_property(box.get(), field.field, parameter.id, limit, multiline)) return false;
      if (std::holds_alternative<unsigned>(*inherited))
        (void)plainroot_ui_widget_set_text_direction_v1(field.field.input, PLAINROOT_UI_TEXT_LTR);
    }
    if (!set_instance_value(field.field.input, active ? override->second : *inherited) ||
        plainroot_ui_widget_set_enabled_v1(field.field.input, active) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_input_callbacks_v1(field.override_switch, overlay_input, nullptr, nullptr, this) !=
            PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_input_callbacks_v1(field.field.input, overlay_input, nullptr, nullptr, this) !=
            PLAINROOT_UI_RESULT_OK) return false;
  }
  clear_field_errors(Sheet::instance);
  if (!replace_child(instance_fields_host_, instance_fields_box_, box.release())) return false;
  instance_for_edit_ = instance.id;
  instance_fields_ = std::move(fields);
  for (const auto action : {Command::apply_instance, Command::discard_instance})
    (void)plainroot_ui_widget_set_visible_v1(buttons_[static_cast<std::size_t>(action)], !instance_fields_.empty());
  return true;
}

void DesignerUi::instance_override_toggled(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  const auto field = std::ranges::find(self.instance_fields_, widget, &InstanceProperty::override_switch);
  std::uint32_t checked = 0;
  if (field == self.instance_fields_.end() || plainroot_ui_switch_get_checked_v1(widget, &checked) != PLAINROOT_UI_RESULT_OK)
    return;
  if (!checked) {
    (void)set_instance_value(field->field.input, field->inherited);
    if (!std::holds_alternative<bool>(field->inherited)) self.set_field_error(field->field, {});
  }
  (void)plainroot_ui_widget_set_enabled_v1(field->field.input, checked);
}

std::optional<std::map<std::string, Parameter>> DesignerUi::read_instance_properties(Property* invalid) const {
  std::map<std::string, Parameter> values;
  for (const auto& field : instance_fields_) {
    std::uint32_t overridden = 0;
    if (plainroot_ui_switch_get_checked_v1(field.override_switch, &overridden) != PLAINROOT_UI_RESULT_OK)
      return std::nullopt;
    if (!overridden) continue;
    if (std::holds_alternative<bool>(field.inherited)) {
      std::uint32_t checked = 0;
      if (plainroot_ui_switch_get_checked_v1(field.field.input, &checked) != PLAINROOT_UI_RESULT_OK) return std::nullopt;
      values.emplace(field.id, checked != 0);
      continue;
    }
    const auto text = field_text(field.field.input);
    auto value = parameter_value(field.property, text);
    const auto descriptor = std::ranges::find(integer_properties, field.property, &IntegerProperty::key);
    if (descriptor != integer_properties.end() && value) {
      const auto number = std::get<unsigned>(*value);
      if (number < descriptor->minimum || number > descriptor->maximum) value.reset();
    }
    if (!value || (field.property == "label" && !valid_label(text))) {
      if (invalid) *invalid = field.field;
      return std::nullopt;
    }
    values.emplace(field.id, std::move(*value));
  }
  return values;
}

bool DesignerUi::has_instance_draft() const {
  const auto* instance = find_instance(selection_);
  return instance && instance_for_edit_ == instance->id && read_instance_properties() != instance->overrides;
}

void DesignerUi::inspect_instance() {
  const auto* instance = find_instance(selection_);
  if (!instance || !switch_to_preview()) return;
  if (instance_for_edit_ != instance->id && !refresh_instance_properties(*instance)) return;
  show_sheet(Sheet::instance);
}

void DesignerUi::edit_instance_definition() {
  if (sheet_ != Sheet::instance || finish_property_edit_first()) return;
  const auto* instance = find_instance(selection_);
  if (!instance) return;
  const auto& views = project_->design.views;
  const auto definition = std::ranges::find(views, instance->partial, &ApplicationView::id);
  if (definition == views.end()) return;
  switch_project_view(static_cast<std::size_t>(definition - views.begin()));
  (void)plainroot_ui_widget_accessibility_perform_action_v1(project_picker_, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

void DesignerUi::apply_instance_properties() {
  if (sheet_ != Sheet::instance || !find_instance(selection_)) return;
  clear_field_errors(Sheet::instance);
  Property invalid;
  auto values = read_instance_properties(&invalid);
  if (!values) {
    if (invalid.input) field_error(invalid, _("Enter a value that matches the parameter."));
    return;
  }
  auto next = project_->design;
  auto& instances = next.views[project_->current_view].instances;
  auto instance = std::ranges::find(instances, selection_, &ViewInstance::id);
  if (instance->overrides == *values) return;
  instance->overrides = std::move(*values);
  if (commit_project(std::move(next)))
    status(refresh() ? _("Instance overrides applied.") : _("Could not update the design view."));
}

bool DesignerUi::refresh_project_picker() {
  if (!project_) return true;
  const std::string_view name = _("Application views");
  auto picker = own_widget(plainroot_ui_dropdown_create_v1(context_, name.data(), text_length(name), 1,
                                                            project_view_selected, this));
  if (!name_widget(picker.get(), name)) return false;
  for (std::size_t index = 0; index < project_->design.views.size(); ++index) {
    const auto& view = project_->design.views[index];
    const auto label = view_label(view);
    if (!add_child(picker.get(), plainroot_ui_list_box_option_create_v1(
        context_, label.data(), text_length(label), static_cast<NodeId>(index), 0))) return false;
  }
  if (plainroot_ui_dropdown_set_value_v1(picker.get(), static_cast<NodeId>(project_->current_view)) !=
      PLAINROOT_UI_RESULT_OK) return false;
  return replace_child(project_picker_host_, project_picker_, picker.release());
}

void DesignerUi::project_view_selected(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  if (!self.project_ || widget != self.project_picker_) return;
  std::int32_t value = 0;
  std::uint32_t has_value = 0;
  if (plainroot_ui_dropdown_get_value_v1(widget, &value, &has_value) != PLAINROOT_UI_RESULT_OK ||
      !has_value || value < 0 || static_cast<std::size_t>(value) >= self.project_->design.views.size())
    return;
  const auto view = static_cast<std::size_t>(value);
  if (view == self.project_->current_view) return;
  if (self.has_property_draft()) {
    (void)plainroot_ui_dropdown_set_value_v1(widget, static_cast<std::int32_t>(self.project_->current_view));
    self.confirm_property_discard([&self, view] { self.switch_project_view(view); });
    return;
  }
  self.switch_project_view(view);
}

void DesignerUi::switch_project_view(std::size_t view) {
  if (!project_ || view >= project_->design.views.size()) return;
  if (sheet_ != Sheet::application) dismiss_sheet(false);
  project_->current_view = view;
  (void)plainroot_ui_dropdown_set_value_v1(project_picker_, static_cast<std::int32_t>(view));
  clear_field_errors(Sheet::instance);
  instance_for_edit_ = 0;
  if (export_problem_ && export_problem_->destination == Problem::Destination::code) export_problem_.reset();
  history_.reset(project_->design.views[view].document);
  selection_ = action_selection_ = property_widget_ = 0;
  if (sheet_ == Sheet::application) refresh_project_fields();
  if (!refresh()) status(_("Could not update the design view."));
}

void DesignerUi::load_project(ApplicationDesign project, bool saved) {
  reset_image_previews();
  instance_for_edit_ = 0;
  selected_credit_ = 0;
  const auto current = std::ranges::find(project.views, project.initial_route, &ApplicationView::id);
  const auto index = static_cast<std::size_t>(current - project.views.begin());
  auto original = saved ? encode_application(project) : std::nullopt;
  project_.emplace();
  project_->design = std::move(project);
  project_->current_view = index;
  project_->next_id = project_next_id(project_->design);
  if (original) project_->saved = std::move(*original);
  history_.reset(project_->design.views[index].document);
  (void)refresh_project_picker();
}

void DesignerUi::new_application() {
  reset_document(true);
  load_project({"org.plainroot.newapplication", "New application", "1.0.0", "", "main",
                {{"main", "Main", ViewRole::page, {}, {}, {}}}, {}}, false);
  if (!refresh()) status(_("Could not update the design view."));
}

bool DesignerUi::refresh_destination_fields(const ApplicationDesign& application, const ApplicationView& page) {
  const bool visible = page.role == ViewRole::page;
  (void)plainroot_ui_widget_set_visible_v1(destination_icon_.group, visible);
  (void)plainroot_ui_widget_set_visible_v1(tab_group_.group, visible);
  if (!visible) return true;
  (void)plainroot_ui_dropdown_set_value_v1(destination_icon_.input, bundled_icon_id(page.destination_icon));
  const std::string_view name = _("Show as a tab in");
  auto picker = own_widget(plainroot_ui_dropdown_create_v1(context_, name.data(), text_length(name), 0, nullptr, nullptr));
  const auto append = [&](std::string_view label, std::int32_t value) {
    return add_child(picker.get(), plainroot_ui_list_box_option_create_v1(context_, label.data(),
        text_length(label), value, 0));
  };
  if (!append(_("Separate destination"), 0) || plainroot_ui_widget_set_input_callbacks_v1(
      picker.get(), overlay_input, nullptr, nullptr, this) != PLAINROOT_UI_RESULT_OK) return false;
  std::int32_t selected = 0;
  for (std::size_t index = 0; index < application.views.size(); ++index) {
    const auto& destination = application.views[index];
    if (!can_group_application_page(application, page, destination)) continue;
    const auto value = static_cast<std::int32_t>(index + 1);
    if (!append(view_label(destination), value)) return false;
    if (destination.id == page.tab_group) selected = value;
  }
  return plainroot_ui_dropdown_set_value_v1(picker.get(), selected) == PLAINROOT_UI_RESULT_OK &&
      replace_child(tab_group_.group, tab_group_.input, picker.release());
}

void DesignerUi::show_confirmation_fields(bool visible) {
  for (const auto* field : {&confirmation_message_, &confirm_label_, &confirm_action_, &cancel_label_, &cancel_action_})
    (void)plainroot_ui_widget_set_visible_v1(field->group, visible);
  (void)plainroot_ui_widget_set_visible_v1(buttons_[static_cast<std::size_t>(Command::preview_confirmation)], visible);
}

void DesignerUi::dialog_presentation_changed(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  if (widget != self.dialog_presentation_.input) return;
  std::int32_t selected = 0;
  std::uint32_t present = 0;
  if (plainroot_ui_dropdown_get_value_v1(widget, &selected, &present) != PLAINROOT_UI_RESULT_OK || !present ||
      selected < 0 || static_cast<std::size_t>(selected) >= dialog_presentations.size()) return;
  self.show_confirmation_fields(dialog_presentations[static_cast<std::size_t>(selected)] == DialogPresentation::confirmation);
}

void DesignerUi::refresh_dialog_fields(const ApplicationView& view) {
  const bool dialog = view.role == ViewRole::dialog;
  (void)plainroot_ui_widget_set_visible_v1(dialog_presentation_.group, dialog);
  if (!dialog) {
    show_confirmation_fields(false);
    return;
  }
  const auto& settings = view.dialog;
  const auto index = std::ranges::find(dialog_presentations, settings.presentation) - dialog_presentations.begin();
  (void)plainroot_ui_dropdown_set_value_v1(dialog_presentation_.input, static_cast<std::int32_t>(index));
  show_confirmation_fields(settings.presentation == DialogPresentation::confirmation);
  replace_text(confirmation_message_.input, settings.message);
  replace_text(confirm_label_.input, settings.confirm_label);
  replace_text(confirm_action_.input, settings.confirm_action);
  replace_text(cancel_label_.input, settings.cancel_label);
  replace_text(cancel_action_.input, settings.cancel_action);
}

bool DesignerUi::read_dialog_settings(const ApplicationDesign& application, ApplicationView& view, bool preview) {
  std::int32_t selected = 0;
  std::uint32_t present = 0;
  if (plainroot_ui_dropdown_get_value_v1(dialog_presentation_.input, &selected, &present) != PLAINROOT_UI_RESULT_OK ||
      !present || selected < 0 || static_cast<std::size_t>(selected) >= dialog_presentations.size()) return false;
  ApplicationDialog dialog{};
  dialog.presentation = dialog_presentations[static_cast<std::size_t>(selected)];
  if (dialog.presentation == DialogPresentation::confirmation) {
    if (!view.document.nodes.empty() || !view.instances.empty())
      return field_error(dialog_presentation_, _("Choose a sheet for a dialog view that contains widgets."));
    dialog.message = field_text(confirmation_message_.input);
    dialog.confirm_label = field_text(confirm_label_.input);
    dialog.confirm_action = field_text(confirm_action_.input);
    dialog.cancel_label = field_text(cancel_label_.input);
    dialog.cancel_action = field_text(cancel_action_.input);
    if (!valid_paragraph_text(dialog.message))
      return field_error(confirmation_message_, _("Enter a confirmation message."));
    if (!valid_label(dialog.confirm_label)) return field_error(confirm_label_, _("Enter a label for the Confirm button."));
    if (!valid_label(dialog.cancel_label)) return field_error(cancel_label_, _("Enter a label for the Cancel button."));
    const auto valid_command = [&](std::string_view command) {
      return valid_action_id(command) && valid_application_action_target(application, command);
    };
    if (!preview && !valid_command(dialog.confirm_action))
      return field_error(confirm_action_, _("Enter a command ID or an existing route or dialog action."));
    if (!preview && !dialog.cancel_action.empty() && !valid_command(dialog.cancel_action))
      return field_error(cancel_action_, _("Enter a command ID or an existing route or dialog action."));
  }
  view.dialog = std::move(dialog);
  return true;
}

void DesignerUi::preview_confirmation() {
  if (!window_ || !project_ || sheet_ != Sheet::application) return;
  const auto& application = project_->design;
  auto current = application.views[project_->current_view];
  if (current.role != ViewRole::dialog) return;
  clear_field_errors(Sheet::application);
  current.title = field_text(view_title_.input);
  if (!valid_label(current.title)) {
    (void)field_error(view_title_, _("Enter a view title."));
    return;
  }
  if (!read_dialog_settings(application, current, true) || current.dialog.presentation != DialogPresentation::confirmation)
    return;
  const auto& dialog = current.dialog;
  plainroot_toolkit_dialog_options_v1 options{};
  options.struct_size = sizeof(options);
  options.title_utf8 = current.title.data();
  options.title_length = text_length(current.title);
  options.message_utf8 = dialog.message.data();
  options.message_length = text_length(dialog.message);
  options.primary_action_utf8 = dialog.confirm_label.data();
  options.primary_action_length = text_length(dialog.confirm_label);
  options.secondary_action_utf8 = dialog.cancel_label.data();
  options.secondary_action_length = text_length(dialog.cancel_label);
  options.text_direction = text_direction_;
  options.dismiss_on_escape = 1;
  if (plainroot_toolkit_window_show_confirmation_dialog_v1(window_, &options) != PLAINROOT_TOOLKIT_RESULT_OK)
    status(_("Could not open the confirmation preview."));
}

bool DesignerUi::refresh_shortcut_picker(const ApplicationDesign& application) {
  const std::string_view title = _("Saved shortcuts");
  auto picker = own_widget(plainroot_ui_dropdown_create_v1(context_, title.data(), text_length(title), 0,
      project_shortcut_selected, this));
  const auto append = [&](std::string_view text, std::int32_t index) {
    return add_child(picker.get(), plainroot_ui_list_box_option_create_v1(context_, text.data(), text_length(text), index, 0));
  };
  if (!append(_("New shortcut"), 0) || plainroot_ui_widget_set_input_callbacks_v1(
      picker.get(), overlay_input, nullptr, nullptr, this) != PLAINROOT_UI_RESULT_OK) return false;
  const auto names = shortcut_scope_labels();
  std::int32_t scope = 0;
  std::uint32_t selected_scope = 0;
  (void)plainroot_ui_dropdown_get_value_v1(shortcut_scope_.input, &scope, &selected_scope);
  std::int32_t selected = 0;
  for (std::size_t index = 0; index < application.shortcuts.size(); ++index) {
    const auto& shortcut = application.shortcuts[index];
    const auto category = std::ranges::find(shortcut_scopes, shortcut.scope) - shortcut_scopes.begin();
    const auto chord = format_shortcut(shortcut.chord);
    const auto caption = std::string(names[category]) + "  ·  \u2066" + chord + "  ·  " +
        shortcut.command + "\u2069";
    if (!append(caption, static_cast<std::int32_t>(index + 1))) return false;
    if (selected_scope && scope == category && field_text(shortcut_command_.input) == shortcut.command) {
      selected = static_cast<std::int32_t>(index + 1);
      replace_text(shortcut_chord_.input, chord);
    }
  }
  return plainroot_ui_dropdown_set_value_v1(picker.get(), selected) == PLAINROOT_UI_RESULT_OK &&
      replace_child(shortcut_picker_.group, shortcut_picker_.input, picker.release());
}

void DesignerUi::project_shortcut_selected(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  if (!self.project_ || widget != self.shortcut_picker_.input) return;
  std::int32_t selected = 0;
  std::uint32_t present = 0;
  if (plainroot_ui_dropdown_get_value_v1(widget, &selected, &present) != PLAINROOT_UI_RESULT_OK || !present ||
      selected < 0 || static_cast<std::size_t>(selected) > self.project_->design.shortcuts.size()) return;
  const auto shortcut = selected > 0 ? self.project_->design.shortcuts[selected - 1] : ApplicationShortcut{};
  const auto scope = std::ranges::find(shortcut_scopes, shortcut.scope);
  (void)plainroot_ui_dropdown_set_value_v1(self.shortcut_scope_.input,
      scope != shortcut_scopes.end() ? static_cast<std::int32_t>(scope - shortcut_scopes.begin()) : 0);
  replace_text(self.shortcut_command_.input, shortcut.command);
  replace_text(self.shortcut_chord_.input, format_shortcut(shortcut.chord));
  self.set_field_error(self.shortcut_command_, {});
  self.set_field_error(self.shortcut_chord_, {});
}

bool DesignerUi::assign_project_shortcut(ApplicationDesign& application) {
  std::int32_t scope = 0;
  std::uint32_t present = 0;
  if (plainroot_ui_dropdown_get_value_v1(shortcut_scope_.input, &scope, &present) != PLAINROOT_UI_RESULT_OK ||
      !present || scope < 0 || static_cast<std::size_t>(scope) >= shortcut_scopes.size()) return false;
  const std::string command(field_text(shortcut_command_.input));
  if (!valid_action_id(command))
    return field_error(shortcut_command_, _("Use lowercase letters, digits, dots, underscores, or hyphens."));
  const std::string source(field_text(shortcut_chord_.input));
  const auto category = shortcut_scopes[scope];
  const auto binding = std::ranges::find_if(application.shortcuts, [&](const auto& shortcut) {
    return shortcut.scope == category && shortcut.command == command;
  });
  if (source.empty()) {
    if (binding == application.shortcuts.end())
      return field_error(shortcut_chord_, _("Enter a shortcut such as Ctrl+Shift+H."));
    application.shortcuts.erase(binding);
    return true;
  }
  auto chord = format_shortcut(source);
  if (chord.empty()) return field_error(shortcut_chord_, _("Enter a shortcut such as Ctrl+Shift+H."));
  for (const auto& shortcut : application.shortcuts) {
    if (shortcut.scope != category || shortcut.command == command || format_shortcut(shortcut.chord) != chord) continue;
    std::array<char, maximum_label_bytes + maximum_action_bytes + 32> message{};
    std::snprintf(message.data(), message.size(), _("This shortcut is already assigned to %s in this scope."),
        shortcut.command.c_str());
    return field_error(shortcut_chord_, message.data());
  }
  if (binding != application.shortcuts.end()) {
    binding->chord = std::move(chord);
  } else {
    if (application.shortcuts.size() >= maximum_application_shortcuts)
      return field_error(shortcut_chord_, _("Remove a saved shortcut before adding another."));
    application.shortcuts.push_back({std::string(category), command, std::move(chord)});
  }
  return true;
}

bool DesignerUi::refresh_about_credits(const ApplicationAbout& about) {
  const std::string_view title = _("About credits");
  auto picker = own_widget(plainroot_ui_dropdown_create_v1(context_, title.data(), text_length(title), 0,
      project_credit_selected, this));
  const auto append = [&](std::string_view text, std::int32_t index) {
    return add_child(picker.get(), plainroot_ui_list_box_option_create_v1(context_, text.data(), text_length(text), index, 0));
  };
  if (!append(_("New credit"), 0) || plainroot_ui_widget_set_input_callbacks_v1(
      picker.get(), overlay_input, nullptr, nullptr, this) != PLAINROOT_UI_RESULT_OK) return false;
  for (std::size_t index = 0; index < about.credits.size(); ++index) {
    const auto& credit = about.credits[index];
    if (!append(credit.role + "  ·  " + credit.name, static_cast<std::int32_t>(index + 1))) return false;
  }
  select_about_credit(about, selected_credit_);
  return plainroot_ui_dropdown_set_value_v1(picker.get(), static_cast<std::int32_t>(selected_credit_)) ==
      PLAINROOT_UI_RESULT_OK && replace_child(credit_picker_.group, credit_picker_.input, picker.release());
}

void DesignerUi::select_about_credit(const ApplicationAbout& about, std::size_t index) {
  selected_credit_ = index <= about.credits.size() ? index : 0;
  const auto credit = selected_credit_ ? about.credits[selected_credit_ - 1] : ApplicationCredit{};
  replace_text(credit_role_.input, credit.role);
  replace_text(credit_name_.input, credit.name);
  (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(Command::remove_credit)], selected_credit_ != 0);
  set_field_error(credit_role_, {});
  set_field_error(credit_name_, {});
}

void DesignerUi::project_credit_selected(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  if (!self.project_ || widget != self.credit_picker_.input) return;
  std::int32_t selected = 0;
  std::uint32_t present = 0;
  if (plainroot_ui_dropdown_get_value_v1(widget, &selected, &present) == PLAINROOT_UI_RESULT_OK && present && selected >= 0)
    self.select_about_credit(self.project_->design.about, static_cast<std::size_t>(selected));
}

bool DesignerUi::edit_about_credit(ApplicationAbout& about, bool remove) {
  if (remove) {
    if (!selected_credit_ || selected_credit_ > about.credits.size()) return false;
    about.credits.erase(about.credits.begin() + selected_credit_ - 1);
    selected_credit_ = 0;
    return true;
  }
  ApplicationCredit credit{std::string(field_text(credit_role_.input)), std::string(field_text(credit_name_.input))};
  if (credit.role.size() > PLAINROOT_TOOLKIT_ABOUT_MAX_CREDIT_ROLE_BYTES || !valid_label(credit.role))
    return field_error(credit_role_, _("Enter a role for this credit."));
  if (!valid_label(credit.name))
    return field_error(credit_name_, _("Enter the name to credit."));
  if (selected_credit_ && selected_credit_ <= about.credits.size()) {
    about.credits[selected_credit_ - 1] = std::move(credit);
    return true;
  }
  if (about.credits.size() >= PLAINROOT_TOOLKIT_ABOUT_MAX_CREDITS)
    return field_error(credit_role_, _("Remove a credit before adding another."));
  about.credits.push_back(std::move(credit));
  selected_credit_ = about.credits.size();
  return true;
}

void DesignerUi::refresh_project_fields() {
  if (!project_) return;
  clear_field_errors(Sheet::application);
  const auto& project = project_->design;
  const auto& current = project.views[project_->current_view];
  replace_text(app_name_.input, project.name);
  replace_text(app_id_.input, project.id);
  replace_text(app_version_.input, project.version);
  replace_text(app_summary_.input, project.summary);
  replace_text(about_title_.input, project.about.title);
  replace_text(about_logo_.input, project.about.logo_resource);
  replace_text(view_title_.input, current.title);
  replace_text(current_view_id_.input, current.id);
  const bool destination = refresh_destination_fields(project, current);
  refresh_dialog_fields(current);
  const bool credits = refresh_about_credits(project.about);
  if (!refresh_shortcut_picker(project) || !destination || !credits) status(_("Could not update the design view."));
  (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(Command::set_initial_view)],
      current.role == ViewRole::page && current.id != project.initial_route);
  (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(Command::add_parameter)],
      current.role == ViewRole::partial && selected_node());
}

bool DesignerUi::dirty() const {
  if (!project_) {
    const auto& current = history_.document();
    return current.nodes != saved_document_.nodes || current.root_spacing != saved_document_.root_spacing;
  }
  const auto bytes = encode_application(project_->design);
  return !bytes || *bytes != project_->saved;
}

bool DesignerUi::has_unsaved_changes() const {
  return has_property_draft() || dirty();
}

std::optional<std::string> DesignerUi::encode_current() const {
  return project_ ? encode_application(project_->design) : encode_document(history_.document());
}

NodeId DesignerUi::next_node_id() const {
  return project_ ? project_->next_id : history_.document().next_id;
}

void DesignerUi::push_project_revision(std::vector<ProjectRevision>& history, std::optional<ViewRename> rename) {
  if (history.size() == project_history_limit) history.erase(history.begin());
  history.push_back({project_->design, std::move(rename)});
}

bool DesignerUi::commit_project(ApplicationDesign next, std::optional<ViewRename> rename) {
  const auto candidate = encode_application(next);
  if (!candidate) {
    show_draft_problem(_("This change would invalidate an application view, reference, or shortcut."));
    return false;
  }
  if (candidate == encode_application(project_->design)) return false;
  const auto current = rename ? rename->to : project_->design.views[project_->current_view].id;
  if (rename) std::swap(rename->from, rename->to);
  push_project_revision(project_->undo, std::move(rename));
  project_->redo.clear();
  project_->design = std::move(next);
  agent_changed_ = true;
  project_->next_id = std::max(project_->next_id, project_next_id(project_->design));
  restore_project_view(current);
  property_widget_ = 0;
  return true;
}

bool DesignerUi::commit_design(Document document) {
  if (!project_) {
    if (!history_.commit(std::move(document))) return false;
    property_widget_ = 0;
    return true;
  }
  auto project = project_->design;
  project.views[project_->current_view].document = std::move(document);
  return commit_project(std::move(project));
}

bool DesignerUi::can_commit_design(const Document& document) const {
  if (!project_) return encode_document(document).has_value();
  auto project = project_->design;
  project.views[project_->current_view].document = document;
  return encode_application(project).has_value();
}

void DesignerUi::edit_structure(Command command) {
  if (!document_open_ || !selected_node() || finish_property_edit_first()) return;
  auto document = history_.document();
  document.next_id = next_node_id();
  const bool duplicate = command == Command::duplicate_widget;
  const auto copies = duplicate ? duplicate_subtree(document, selection_) : std::map<NodeId, NodeId>{};
  const auto wrapper = duplicate ? std::nullopt : wrap_in_column(document, selection_, _("Column"));
  if (copies.empty() && !wrapper) {
    status(_("This widget cannot be duplicated or wrapped in its current layout."));
    return;
  }

  if (project_) {
    auto next = project_->design;
    auto& view = next.views[project_->current_view];
    const std::size_t original_instances = view.instances.size();
    for (std::size_t index = 0; index < original_instances; ++index) {
      auto& instance = view.instances[index];
      if (wrapper && instance.before == selection_) instance.before = *wrapper;
      if (!copies.contains(instance.parent)) continue;
      if (document.next_id == std::numeric_limits<NodeId>::max()) {
        status(_("The design has reached its widget limit."));
        return;
      }
      auto copy = instance;
      copy.id = document.next_id++;
      copy.parent = copies.at(instance.parent);
      if (copy.before) copy.before = copies.at(copy.before);
      view.instances.push_back(std::move(copy));
    }
    view.document = std::move(document);
    if (!commit_project(std::move(next))) return;
  } else if (!commit_design(std::move(document))) {
    status(_("The design exceeds the saved file size limit."));
    return;
  }
  if (!refresh()) {
    status(_("Could not update the design view."));
    return;
  }
  status(duplicate ? _("Widget duplicated.") : _("Widget wrapped in a column."));
}

bool DesignerUi::restore_project(bool undo) {
  auto& source = undo ? project_->undo : project_->redo;
  auto& destination = undo ? project_->redo : project_->undo;
  if (source.empty()) return false;
  auto id = project_->design.views[project_->current_view].id;
  auto revision = std::move(source.back());
  if (auto& rename = revision.rename) {
    if (id == rename->from) id = rename->to;
    std::swap(rename->from, rename->to);
  }
  push_project_revision(destination, std::move(revision.rename));
  project_->design = std::move(revision.design);
  agent_changed_ = true;
  source.pop_back();
  restore_project_view(id);
  (void)refresh_project_picker();
  if (sheet_ == Sheet::application) refresh_project_fields();
  return true;
}

void DesignerUi::restore_project_view(std::string_view id) {
  const auto current = std::ranges::find(project_->design.views, id, &ApplicationView::id);
  const bool removed = current == project_->design.views.end();
  project_->current_view = (removed
      ? std::ranges::find(project_->design.views, project_->design.initial_route, &ApplicationView::id)
      : current) - project_->design.views.begin();
  if (removed) {
    selection_ = 0;
    action_selection_ = 0;
  }
  history_.reset(project_->design.views[project_->current_view].document);
  instance_for_edit_ = 0;
  clear_field_errors(Sheet::instance);
}

void DesignerUi::edit_project(Command command) {
  if (!project_ || finish_property_edit_first()) return;
  clear_field_errors(Sheet::application);
  auto next = project_->design;
  auto& view = next.views[project_->current_view];
  std::optional<ViewRename> rename;
  switch (command) {
    case Command::apply_application: {
      if (view.role == ViewRole::dialog && !read_dialog_settings(next, view)) return;
      const auto id = field_text(current_view_id_.input);
      if (id != view.id) {
        if (!valid_project_id(id) || std::ranges::contains(next.views, id, &ApplicationView::id)) {
          (void)field_error(current_view_id_, _("Use a unique view ID with lowercase letters, digits, or underscores."));
          return;
        }
        rename = ViewRename{view.id, std::string(id)};
        if (!rename_application_view(next, rename->from, rename->to)) {
          (void)field_error(current_view_id_, _("This view ID conflicts with an application reference or shortcut."));
          return;
        }
      }
      next.id = field_text(app_id_.input);
      next.name = field_text(app_name_.input);
      next.version = field_text(app_version_.input);
      next.summary = field_text(app_summary_.input);
      next.about.title = field_text(about_title_.input);
      next.about.logo_resource = field_text(about_logo_.input);
      if (!next.about.title.empty() && !valid_label(next.about.title)) {
        (void)field_error(about_title_, _("Enter a single line for the About dialog title."));
        return;
      }
      if (!valid_numeric_key(next.about.logo_resource)) {
        (void)field_error(about_logo_, _("Use a resource ID starting with a letter or underscore."));
        return;
      }
      auto& current = next.views[project_->current_view];
      current.title = field_text(view_title_.input);
      if (current.role == ViewRole::page) {
        std::int32_t icon = 0, group = 0;
        std::uint32_t present = 0;
        if (plainroot_ui_dropdown_get_value_v1(destination_icon_.input, &icon, &present) != PLAINROOT_UI_RESULT_OK ||
            !present) return;
        const char* name = plainroot_ui_icon_name_v1(static_cast<std::uint32_t>(icon));
        current.destination_icon = name ? name : "";
        if (plainroot_ui_dropdown_get_value_v1(tab_group_.input, &group, &present) != PLAINROOT_UI_RESULT_OK ||
            !present || group < 0 || static_cast<std::size_t>(group) > next.views.size() ||
            (group && !can_group_application_page(next, current, next.views[group - 1]))) {
          (void)field_error(tab_group_, _("Choose a standalone destination for this tab."));
          return;
        }
        current.tab_group = group ? next.views[group - 1].id : std::string{};
      }
      break;
    }
    case Command::set_initial_view:
      if (view.role != ViewRole::page) return;
      next.initial_route = view.id;
      break;
    case Command::add_page:
    case Command::add_partial:
    case Command::add_dialog: {
      const auto id = field_text(new_view_id_.input);
      const auto title = field_text(new_view_title_.input);
      if (!valid_project_id(id) || std::ranges::contains(next.views, id, &ApplicationView::id)) {
        (void)field_error(new_view_id_, _("Use a unique view ID with lowercase letters, digits, or underscores."));
        return;
      }
      if (!valid_label(title)) {
        (void)field_error(new_view_title_, _("Enter a view title."));
        return;
      }
      const auto role = command == Command::add_page ? ViewRole::page :
          command == Command::add_dialog ? ViewRole::dialog : ViewRole::partial;
      next.views.push_back({std::string(id), std::string(title), role, {}, {}, {}});
      break;
    }
    case Command::add_parameter:
      if (view.role != ViewRole::partial || !selected_node()) return;
      view.parameters.push_back({std::string(field_text(parameter_id_.input)), selection_,
                                 std::string(field_text(parameter_property_.input))});
      break;
    case Command::insert_partial: {
      if (project_->next_id >= std::numeric_limits<NodeId>::max()) return;
      const auto id = field_text(partial_id_.input);
      const auto partial = std::ranges::find(next.views, id, &ApplicationView::id);
      if (partial == next.views.end() || partial->role != ViewRole::partial) {
        (void)field_error(partial_id_, _("Choose an existing partial view ID."));
        return;
      }
      const auto position = insertion_for_selection();
      ViewInstance instance{project_->next_id, std::string(id), position.parent, position.before, {}};
      const auto key = field_text(parameter_id_.input);
      if (!key.empty()) {
        const auto parameter = std::ranges::find(partial->parameters, key, &ViewParameter::id);
        const auto value = parameter == partial->parameters.end() ? std::nullopt :
            parameter_value(parameter->property, field_text(override_value_.input));
        if (!value) {
          (void)field_error(override_value_, _("Enter an override that matches the selected parameter."));
          return;
        }
        instance.overrides.emplace(key, *value);
      }
      view.instances.push_back(std::move(instance));
      break;
    }
    case Command::assign_shortcut:
      if (!assign_project_shortcut(next)) return;
      break;
    case Command::apply_credit:
    case Command::remove_credit:
      if (!edit_about_credit(next.about, command == Command::remove_credit)) return;
      break;
    default: return;
  }

  if (!commit_project(std::move(next), std::move(rename))) return;
  (void)refresh_project_picker();
  refresh_project_fields();
  status(refresh() ? _("Application updated.") : _("Could not update the design view."));
}

}  // namespace plainroot::designer
