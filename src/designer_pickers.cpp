#include "designer_ui.hpp"
#include "designer_ui_helpers.hpp"
#include "picker_properties.hpp"

#include <algorithm>

namespace plainroot::designer {
namespace {

constexpr std::array<std::string_view, 3> calendar_tokens{"", "islamic_civil", "hebrew"};

int choice(const plainroot_ui_widget* input) {
  int32_t value = -1;
  uint32_t present = 0;
  return plainroot_ui_dropdown_get_value_v1(input, &value, &present) ==
      PLAINROOT_UI_RESULT_OK && present ? value : -1;
}

}  // namespace

bool DesignerUi::add_picker_fields(plainroot_ui_widget* parent) {
  const auto text_field = [&](Property& field, std::string_view title, unsigned limit, bool ltr) {
    return add_property(parent, field, title, limit) &&
        (!ltr || plainroot_ui_widget_set_text_direction_v1(field.input, PLAINROOT_UI_TEXT_LTR) ==
                     PLAINROOT_UI_RESULT_OK) &&
        plainroot_ui_widget_set_input_callbacks_v1(field.input, overlay_input, nullptr, nullptr, this) ==
            PLAINROOT_UI_RESULT_OK;
  };
  return text_field(picker_binding_, _("Picker binding"), maximum_action_bytes, true) &&
      text_field(picker_value_, _("Starting value"), 10, true) &&
      text_field(picker_limits_[0], _("Minimum value"), 10, true) &&
      text_field(picker_limits_[1], _("Maximum value"), 10, true) &&
      text_field(picker_today_, _("Today marker (YYYY-MM-DD)"), 10, true) &&
      add_appearance_field(parent, picker_calendar_, _("Calendar"),
          std::array<std::string_view, 3>{_("Gregorian"), _("Islamic Civil"), _("Hebrew")}) &&
      add_appearance_field(parent, picker_first_weekday_, _("First weekday"),
          std::array<std::string_view, 8>{_("Automatic"), _("Sunday"), _("Monday"), _("Tuesday"),
              _("Wednesday"), _("Thursday"), _("Friday"), _("Saturday")}) &&
      add_appearance_field(parent, picker_hours_, _("Clock format"),
          std::array<std::string_view, 2>{_("24-hour"), _("12-hour")}) &&
      add_appearance_field(parent, picker_mode_, _("Initial time entry mode"),
          std::array<std::string_view, 2>{_("Clock"), _("Keyboard")}) &&
      text_field(picker_labels_[0], _("AM label"), maximum_label_bytes, false) &&
      text_field(picker_labels_[1], _("PM label"), maximum_label_bytes, false) &&
      text_field(picker_labels_[2], _("Clock button label"), maximum_label_bytes, false) &&
      text_field(picker_labels_[3], _("Keyboard button label"), maximum_label_bytes, false);
}

void DesignerUi::refresh_picker_fields(const Node& node) {
  const bool date = node.kind == Kind::date_picker;
  const bool time = node.kind == Kind::time_picker;
  const auto& options = node.picker;
  const auto text = [](const Property& field, bool visible, std::string_view value) {
    (void)plainroot_ui_widget_set_visible_v1(field.group, visible);
    if (visible) {
      replace_text(field.input, value);
      (void)plainroot_ui_form_field_set_error_v1(field.group, "", 0);
    }
  };
  const auto select = [](const Property& field, bool visible, int32_t index) {
    (void)plainroot_ui_widget_set_visible_v1(field.group, visible);
    if (visible) (void)plainroot_ui_dropdown_set_value_v1(field.input, index);
  };
  text(picker_binding_, date || time, picker_binding(node));
  text(picker_value_, date || time, node.value);
  for (std::size_t index = 0; index < picker_range_properties.size(); ++index)
    text(picker_limits_[index], date || time, options.*picker_range_properties[index].value);
  text(picker_today_, date, options.today);
  select(picker_calendar_, date, static_cast<int32_t>(calendar_id(options.calendar)));
  select(picker_first_weekday_, date, options.first_weekday ? *options.first_weekday + 1 : 0);
  select(picker_hours_, time, options.hour_cycle == 12);
  select(picker_mode_, time, options.mode == "input");
  for (std::size_t index = 0; index < time_picker_labels.size(); ++index)
    text(picker_labels_[index], time, options.*time_picker_labels[index].value);
}

bool DesignerUi::read_picker_fields(const Document& document, Node& node) {
  const bool date = node.kind == Kind::date_picker;
  auto& options = node.picker;
  options.binding = field_text(picker_binding_.input);
  if (options.binding == "picker_" + std::to_string(node.id)) options.binding.clear();
  const auto binding = picker_binding(node);
  if (!valid_numeric_key(options.binding) || std::ranges::any_of(document.nodes, [&](const Node& peer) {
        return peer.id != node.id && is_date_time_picker(peer.kind) && picker_binding(peer) == binding;
      }))
    return field_error(picker_binding_, _("Use a unique picker binding with letters, digits, and underscores."));

  const auto format = date ? _("Enter a date as YYYY-MM-DD.") : _("Enter a 24-hour time as HH:MM.");
  node.value = field_text(picker_value_.input);
  if (!valid_picker_value(node.kind, node.value)) return field_error(picker_value_, format);
  for (std::size_t index = 0; index < picker_range_properties.size(); ++index) {
    auto& value = options.*picker_range_properties[index].value;
    const auto& field = picker_limits_[index];
    value = field_text(field.input);
    if (!value.empty() && !valid_picker_value(node.kind, value)) return field_error(field, format);
  }
  if ((!options.minimum.empty() && node.value < options.minimum) ||
      (!options.maximum.empty() && node.value > options.maximum))
    return field_error(picker_value_, _("Enter a starting value within the limits."));

  if (date) {
    options.today = field_text(picker_today_.input);
    if (!options.today.empty() && !parse_civil_date(options.today)) return field_error(picker_today_, format);
    const auto calendar = choice(picker_calendar_.input);
    const auto weekday = choice(picker_first_weekday_.input);
    if (calendar < 0 || static_cast<std::size_t>(calendar) >= calendar_tokens.size() ||
        weekday < 0 || weekday > 7) return false;
    options.calendar = calendar_tokens[static_cast<std::size_t>(calendar)];
    options.first_weekday = weekday == 0 ? std::nullopt : std::optional<unsigned>(weekday - 1);
  } else {
    const auto hours = choice(picker_hours_.input);
    const auto mode = choice(picker_mode_.input);
    if (hours < 0 || mode < 0) return false;
    options.hour_cycle = hours == 0 ? 24 : 12;
    options.mode = mode == 0 ? "" : "input";
    for (std::size_t index = 0; index < time_picker_labels.size(); ++index) {
      const auto& field = picker_labels_[index];
      auto& label = options.*time_picker_labels[index].value;
      label = field_text(field.input);
      const bool optional = options.hour_cycle == 24 && index < 2;
      if ((!optional || !label.empty()) && !valid_label(label))
        return field_error(field, _("Enter a short, single-line label."));
    }
  }
  return true;
}

}  // namespace plainroot::designer
