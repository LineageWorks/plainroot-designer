#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <utility>

namespace plainroot::designer {
namespace {

// Use the enclosing form field as the control's identity. A replacement
// dropdown follows the old one while destruction is deferred during input.
void visit_property_controls(const plainroot_ui_widget* widget, const plainroot_ui_widget* group,
    const auto& read) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(widget, &info) != PLAINROOT_UI_RESULT_OK) return;
  if (info.role == PLAINROOT_UI_WIDGET_FORM_FIELD) group = widget;
  if (read(widget, group ? group : widget, info.role)) return;
  std::size_t count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(widget, &count) != PLAINROOT_UI_RESULT_OK) return;
  for (std::size_t index = 0; index < count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(widget, index, &child) == PLAINROOT_UI_RESULT_OK)
      visit_property_controls(child, group, read);
  }
}

}  // namespace

DesignerUi::PropertyValues DesignerUi::read_property_values() const {
  PropertyValues values;
  visit_property_controls(properties_, nullptr, [&](const auto* widget, const auto* key, std::uint32_t role) {
    if (key == edit_option_.group || key == span_choice_.group || key == table_column_choice_.group) return true;
    switch (role) {
      case PLAINROOT_UI_WIDGET_TEXT_FIELD:
      case PLAINROOT_UI_WIDGET_TEXT_AREA: {
        const char* bytes = nullptr;
        std::uint32_t length = 0;
        if (plainroot_ui_text_field_get_text_v1(widget, &bytes, &length) == PLAINROOT_UI_RESULT_OK && bytes)
          values.insert_or_assign(key, std::string(bytes, length));
        return true;
      }
      case PLAINROOT_UI_WIDGET_DROPDOWN: {
        std::int32_t value = 0;
        std::uint32_t present = 0;
        if (plainroot_ui_dropdown_get_value_v1(widget, &value, &present) == PLAINROOT_UI_RESULT_OK && present)
          values.insert_or_assign(key, value);
        return true;
      }
      case PLAINROOT_UI_WIDGET_SWITCH: {
        std::uint32_t checked = 0;
        if (plainroot_ui_switch_get_checked_v1(widget, &checked) == PLAINROOT_UI_RESULT_OK)
          values.insert_or_assign(key, checked != 0);
        return true;
      }
      default: return false;
    }
  });
  return values;
}

void DesignerUi::note_clean_property(const Property& field) {
  // Collection navigation loads the selected row's fields. The collection
  // itself is compared with the applied node independently of those fields.
  if (field_problems_.contains(field.group)) set_field_error(field, {});
  if (auto previous = applied_properties_.find(field.group); previous != applied_properties_.end()) {
    if (std::holds_alternative<std::string>(previous->second)) {
      previous->second = std::string(field_text(field.input));
    } else {
      std::int32_t value = 0;
      std::uint32_t present = 0;
      if (plainroot_ui_dropdown_get_value_v1(field.input, &value, &present) == PLAINROOT_UI_RESULT_OK && present)
        previous->second = value;
    }
  }
}

bool DesignerUi::has_property_draft() const {
  if (has_instance_draft()) return true;
  const auto* node = selected_node();
  if (!property_widget_ || !node || node->id != property_widget_) return false;
  return (has_selection_options(node->kind) && selection_draft_.options != node->selection.options) ||
      (node->kind == Kind::rich_text && span_draft_ != node->spans) ||
      (node->kind == Kind::table && table_columns_ != node->table.columns) ||
      read_property_values() != applied_properties_;
}

void DesignerUi::discard_property_draft() {
  if (const auto* instance = find_instance(selection_); instance && instance_for_edit_ == instance->id) {
    (void)refresh_instance_properties(*instance);
    return;
  }
  property_widget_ = 0;
  refresh_inspector();
}

bool DesignerUi::finish_property_edit_first() {
  if (!has_property_draft()) return false;
  inspect_outline();
  status(_("Apply or discard the property edits to continue."));
  return true;
}

void DesignerUi::confirm_property_discard(std::function<void()> continuation) {
  if (!window_) {
    (void)finish_property_edit_first();
    return;
  }
  const bool instance = has_instance_draft();
  confirm_discard_action(instance ? _("Discard override edits?") : _("Discard property edits?"),
      instance ? _("Apply the instance overrides to update the design.") :
      _("These edits are still in Properties. Apply them to update the design."), _("Keep editing"),
      [this, continue_after_discard = std::move(continuation)](bool confirmed) {
        if (!confirmed) {
          inspect_outline();
          return;
        }
        discard_property_draft();
        continue_after_discard();
      });
}

}  // namespace plainroot::designer
