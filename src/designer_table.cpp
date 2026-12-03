#include "designer_ui.hpp"
#include "designer_ui_helpers.hpp"

#include <algorithm>
#include <charconv>

namespace plainroot::designer {

bool DesignerUi::add_table_fields(plainroot_ui_widget* parent) {
  auto section = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0));
  if (!section) return false;
  const std::string_view choice = _("Column to edit");
  table_column_choice_.group = plainroot_ui_form_field_create_v1(
      context_, choice.data(), text_length(choice), nullptr, 0, 4, 0);
  const std::string_view actions_name = _("Table columns");
  auto actions = own_widget(plainroot_ui_toolbar_create_v1(context_, actions_name.data(), text_length(actions_name), 0));
  if (!add_property(section.get(), table_collection_, _("Collection ID"), maximum_action_bytes) ||
      !add_appearance_field(section.get(), table_key_type_, _("Item key type"),
          std::array<std::string_view, table_key_types.size()>{_("Text"), _("Signed integer"), _("Unsigned integer")}) ||
      !add_child(section.get(), table_column_choice_.group) ||
      !add_child(actions.get(), icon_button(Command::add_table_column, PLAINROOT_UI_ICON_ADD, _("Add column"))) ||
      !add_child(actions.get(), icon_button(Command::remove_table_column, PLAINROOT_UI_ICON_DELETE, _("Remove column"))) ||
      !add_child(actions.get(), icon_button(Command::move_table_column_up, PLAINROOT_UI_ICON_ARROW_UP, _("Move column up"))) ||
      !add_child(actions.get(), icon_button(Command::move_table_column_down, PLAINROOT_UI_ICON_ARROW_DOWN, _("Move column down"))) ||
      !add_child(section.get(), actions.release()) ||
      !add_property(section.get(), table_field_, _("Text field ID"), maximum_action_bytes) ||
      !add_property(section.get(), table_header_, _("Column header"), maximum_label_bytes) ||
      !add_property(section.get(), table_weight_, _("Column width weight"), 3) ||
      !add_property(section.get(), table_sample_, _("Preview cell text"), maximum_label_bytes) ||
      !add_child(section.get(), button(Command::update_table_column, _("Update column"), PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL)))
    return false;
  for (auto* widget : {table_collection_.input, table_field_.input, table_weight_.input})
    if (plainroot_ui_widget_set_text_direction_v1(widget, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK)
      return false;
  for (auto* widget : {table_collection_.input, table_field_.input, table_header_.input, table_weight_.input,
      table_sample_.input, buttons_[static_cast<std::size_t>(Command::add_table_column)],
      buttons_[static_cast<std::size_t>(Command::remove_table_column)],
      buttons_[static_cast<std::size_t>(Command::move_table_column_up)],
      buttons_[static_cast<std::size_t>(Command::move_table_column_down)],
      buttons_[static_cast<std::size_t>(Command::update_table_column)]})
    if (plainroot_ui_widget_set_input_callbacks_v1(widget, overlay_input, nullptr, nullptr, this) != PLAINROOT_UI_RESULT_OK)
      return false;
  table_fields_ = section.get();
  return plainroot_ui_widget_set_visible_v1(section.get(), 0) == PLAINROOT_UI_RESULT_OK &&
      add_child(parent, section.release());
}

void DesignerUi::refresh_table_fields(const Node& node) {
  const bool show = node.kind == Kind::table;
  (void)plainroot_ui_widget_set_visible_v1(table_fields_, show);
  if (!show) return;
  table_columns_ = node.table.columns;
  table_column_index_ = 0;
  replace_text(table_collection_.input, node.table.collection);
  const auto key_type = std::ranges::find(table_key_types, node.table.key_type) - table_key_types.begin();
  (void)plainroot_ui_dropdown_set_value_v1(table_key_type_.input, static_cast<int32_t>(key_type));
  (void)plainroot_ui_form_field_set_error_v1(table_collection_.group, "", 0);
  if (!refresh_table_column_choices()) status(_("Could not update the design view."));
}

bool DesignerUi::refresh_table_column_choices() {
  const std::string_view name = _("Column to edit");
  auto dropdown = own_widget(plainroot_ui_dropdown_create_v1(
      context_, name.data(), text_length(name), 0, table_column_selected, this));
  if (!name_widget(dropdown.get(), name) ||
      plainroot_ui_widget_set_input_callbacks_v1(dropdown.get(), overlay_input, nullptr, nullptr, this) !=
          PLAINROOT_UI_RESULT_OK) return false;
  for (std::size_t index = 0; index < table_columns_.size(); ++index) {
    const auto& label = table_columns_[index].header;
    if (!add_child(dropdown.get(), plainroot_ui_list_box_option_create_v1(
          context_, label.data(), text_length(label), static_cast<int32_t>(index), 0))) return false;
  }
  if (plainroot_ui_dropdown_set_value_v1(dropdown.get(), static_cast<int32_t>(table_column_index_)) !=
          PLAINROOT_UI_RESULT_OK ||
      !replace_child(table_column_choice_.group, table_column_choice_.input, dropdown.release())) return false;
  refresh_table_column_fields();
  return true;
}

void DesignerUi::table_column_selected(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  int32_t selected = 0;
  uint32_t present = 0;
  if (plainroot_ui_dropdown_get_value_v1(widget, &selected, &present) != PLAINROOT_UI_RESULT_OK ||
      !present || selected < 0 || static_cast<std::size_t>(selected) >= self.table_columns_.size() ||
      static_cast<std::size_t>(selected) == self.table_column_index_) return;
  auto columns = self.table_columns_;
  if (!self.read_table_column(columns)) {
    (void)plainroot_ui_dropdown_set_value_v1(widget, static_cast<std::int32_t>(self.table_column_index_));
    return;
  }
  self.table_column_index_ = static_cast<std::size_t>(selected);
  if (columns == self.table_columns_) {
    self.refresh_table_column_fields();
  } else {
    self.table_columns_ = std::move(columns);
    if (self.refresh_table_column_choices())
      (void)plainroot_ui_widget_accessibility_perform_action_v1(
          self.table_column_choice_.input, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
    else
      self.status(_("Could not update the design view."));
  }
}

void DesignerUi::refresh_table_column_fields() {
  if (table_column_index_ >= table_columns_.size()) return;
  const auto& column = table_columns_[table_column_index_];
  replace_text(table_field_.input, column.field);
  replace_text(table_header_.input, column.header);
  replace_text(table_weight_.input, std::to_string(column.width_weight));
  replace_text(table_sample_.input, column.sample);
  for (const auto* field : {&table_field_, &table_header_, &table_weight_, &table_sample_}) {
    (void)plainroot_ui_form_field_set_error_v1(field->group, "", 0);
    note_clean_property(*field);
  }
  const auto enable = [&](Command command, bool enabled) {
    (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(command)], enabled);
  };
  enable(Command::add_table_column, table_columns_.size() < maximum_table_columns);
  enable(Command::remove_table_column, table_columns_.size() > 1);
  enable(Command::move_table_column_up, table_column_index_ != 0);
  enable(Command::move_table_column_down, table_column_index_ + 1 < table_columns_.size());
}

bool DesignerUi::read_table_column(std::vector<TableColumn>& columns) {
  if (table_column_index_ >= columns.size()) return false;
  auto& column = columns[table_column_index_];
  const auto field = field_text(table_field_.input);
  if (field.empty() || !valid_numeric_key(field))
    return field_error(table_field_, _("Start with a letter or underscore. Use letters, digits, and underscores."));
  if (field != column.field && std::ranges::find(columns, field, &TableColumn::field) != columns.end())
    return field_error(table_field_, _("Each column needs a unique text field ID."));
  const auto header = field_text(table_header_.input);
  if (!valid_label(header)) return field_error(table_header_, _("Enter a column header."));
  const auto weight_text = field_text(table_weight_.input);
  unsigned weight = 0;
  const auto parsed = std::from_chars(weight_text.data(), weight_text.data() + weight_text.size(), weight);
  if (parsed.ec != std::errc{} || parsed.ptr != weight_text.data() + weight_text.size() || weight > 100)
    return field_error(table_weight_, _("Enter a whole number from 0 to 100."));
  const auto sample = field_text(table_sample_.input);
  if (!sample.empty() && !valid_label(sample))
    return field_error(table_sample_, _("Enter a single line of sample text."));
  column = {std::string(field), std::string(header), weight, std::string(sample)};
  return true;
}

bool DesignerUi::read_table_fields(Node& node) {
  const auto collection = field_text(table_collection_.input);
  if (collection.empty() || !valid_numeric_key(collection))
    return field_error(table_collection_, _("Start with a letter or underscore. Use letters, digits, and underscores."));
  auto columns = table_columns_;
  if (!read_table_column(columns)) return false;
  if (std::ranges::none_of(columns, [](const auto& column) { return column.width_weight > 0; }))
    return field_error(table_weight_, _("At least one column needs a positive width weight."));
  int32_t key_type = 0;
  uint32_t present = 0;
  if (plainroot_ui_dropdown_get_value_v1(table_key_type_.input, &key_type, &present) != PLAINROOT_UI_RESULT_OK ||
      !present || key_type < 0 || static_cast<std::size_t>(key_type) >= table_key_types.size()) return false;
  node.table = {std::string(collection), std::move(columns), std::string(table_key_types[key_type])};
  return true;
}

void DesignerUi::edit_table_column(Command command) {
  const auto* node = selected_node();
  if (sheet_ != Sheet::properties || !node || node->kind != Kind::table ||
      table_column_index_ >= table_columns_.size()) return;
  auto columns = table_columns_;
  if (command != Command::remove_table_column && !read_table_column(columns)) return;
  auto index = table_column_index_;
  switch (command) {
    case Command::add_table_column: {
      if (columns.size() == maximum_table_columns) return;
      unsigned number = 1;
      std::string field;
      do {
        field = "field_" + std::to_string(number++);
      } while (std::ranges::find(columns, field, &TableColumn::field) != columns.end());
      ++index;
      columns.insert(columns.begin() + index, {std::move(field), _("New column")});
      break;
    }
    case Command::remove_table_column:
      if (columns.size() == 1) return;
      columns.erase(columns.begin() + index);
      index = std::min(index, columns.size() - 1);
      break;
    case Command::move_table_column_up:
      if (index == 0) return;
      std::swap(columns[index], columns[index - 1]);
      --index;
      break;
    case Command::move_table_column_down:
      if (index + 1 == columns.size()) return;
      std::swap(columns[index], columns[index + 1]);
      ++index;
      break;
    case Command::update_table_column: break;
    default: return;
  }
  table_columns_ = std::move(columns);
  table_column_index_ = index;
  if (!refresh_table_column_choices()) {
    status(_("Could not update the design view."));
    return;
  }
  auto* next_focus = command == Command::add_table_column ? table_field_.input : table_column_choice_.input;
  if (command != Command::update_table_column)
    (void)plainroot_ui_widget_accessibility_perform_action_v1(next_focus, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

}  // namespace plainroot::designer
