#include "designer_ui.hpp"
#include "designer_ui_helpers.hpp"

#include <algorithm>

namespace plainroot::designer {

bool DesignerUi::add_repeat_fields(plainroot_ui_widget* parent) {
  if (!add_property(parent, repeat_collection_, _("Collection ID"), maximum_action_bytes) ||
      !add_appearance_field(parent, repeat_key_type_, _("Item key type"),
          std::array<std::string_view, table_key_types.size()>{_("Text"), _("Signed integer"), _("Unsigned integer")}) ||
      !add_property(parent, repeat_model_field_, _("Model field ID"), maximum_action_bytes))
    return false;
  for (auto* field : {repeat_collection_.input, repeat_model_field_.input})
    if (plainroot_ui_widget_set_text_direction_v1(field, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_input_callbacks_v1(field, overlay_input, nullptr, nullptr, this) !=
            PLAINROOT_UI_RESULT_OK) return false;
  return true;
}

void DesignerUi::refresh_repeat_fields(const Node& node) {
  const bool scope = node.kind == Kind::repeat;
  const bool field = supports_model_field(node.kind) && containing_repeat(history_.document(), node);
  (void)plainroot_ui_widget_set_visible_v1(repeat_collection_.group, scope);
  (void)plainroot_ui_widget_set_visible_v1(repeat_key_type_.group, scope);
  (void)plainroot_ui_widget_set_visible_v1(repeat_model_field_.group, field);
  if (scope) {
    replace_text(repeat_collection_.input, node.repeat.collection);
    (void)plainroot_ui_form_field_set_error_v1(repeat_collection_.group, "", 0);
    const auto index = std::ranges::find(table_key_types, node.repeat.key_type) - table_key_types.begin();
    (void)plainroot_ui_dropdown_set_value_v1(repeat_key_type_.input, static_cast<int32_t>(index));
  }
  if (field) {
    replace_text(repeat_model_field_.input, node.model_field);
    (void)plainroot_ui_form_field_set_error_v1(repeat_model_field_.group, "", 0);
  }
}

bool DesignerUi::read_repeat_fields(const Document& document, Node& node) {
  if (node.kind == Kind::repeat) {
    const auto collection = field_text(repeat_collection_.input);
    if (collection.empty() || !valid_numeric_key(collection))
      return field_error(repeat_collection_, _("Start with a letter or underscore. Use letters, digits, and underscores."));
    int32_t index = 0;
    uint32_t present = 0;
    if (plainroot_ui_dropdown_get_value_v1(repeat_key_type_.input, &index, &present) != PLAINROOT_UI_RESULT_OK ||
        !present || index < 0 || static_cast<std::size_t>(index) >= table_key_types.size()) return false;
    node.repeat = {std::string(collection), std::string(table_key_types[index])};
  } else if (supports_model_field(node.kind)) {
    const auto* scope = containing_repeat(document, node);
    if (!scope) return true;
    const auto field = field_text(repeat_model_field_.input);
    if (field.empty() && node.kind == Kind::row_selection)
      return field_error(repeat_model_field_, _("Enter the Boolean field for this row’s selection."));
    if (!valid_numeric_key(field))
      return field_error(repeat_model_field_, _("Start with a letter or underscore. Use letters, digits, and underscores."));
    node.model_field = field;
    if (!repeat_fields(document, scope->id))
      return field_error(repeat_model_field_, _("Use different field IDs for text and selection."));
  }
  return true;
}

}  // namespace plainroot::designer
