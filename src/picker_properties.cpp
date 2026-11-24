#include "picker_properties.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>

namespace plainroot::designer {
namespace {

constexpr std::array calendars{
    std::pair{"gregorian", "PLAINROOT_UI_CALENDAR_GREGORIAN"},
    std::pair{"islamic_civil", "PLAINROOT_UI_CALENDAR_ISLAMIC_CIVIL"},
    std::pair{"hebrew", "PLAINROOT_UI_CALENDAR_HEBREW"},
};

bool read_decimal(std::string_view text, unsigned& output) {
  const auto end = text.data() + text.size();
  const auto parsed = std::from_chars(text.data(), end, output);
  return parsed.ec == std::errc{} && parsed.ptr == end;
}

plainroot_ui_string_v1 label(std::string_view text) {
  return {text.data(), static_cast<uint32_t>(text.size())};
}

}  // namespace

std::optional<plainroot_core_civil_date_v1> parse_civil_date(std::string_view text) {
  unsigned year = 0, month = 0, day = 0;
  if (text.size() != 10 || text[4] != '-' || text[7] != '-' ||
      !read_decimal(text.substr(0, 4), year) ||
      !read_decimal(text.substr(5, 2), month) ||
      !read_decimal(text.substr(8, 2), day) || year == 0 ||
      !std::chrono::year_month_day(std::chrono::year(static_cast<int>(year)),
          std::chrono::month(month), std::chrono::day(day)).ok())
    return std::nullopt;
  return plainroot_core_civil_date_v1{sizeof(plainroot_core_civil_date_v1),
                                     static_cast<int32_t>(year), month, day};
}

std::optional<plainroot_core_time_of_day_v1> parse_wall_time(std::string_view text) {
  unsigned hour = 0, minute = 0;
  if (text.size() != 5 || text[2] != ':' ||
      !read_decimal(text.substr(0, 2), hour) ||
      !read_decimal(text.substr(3, 2), minute) || hour >= 24 || minute >= 60)
    return std::nullopt;
  return plainroot_core_time_of_day_v1{sizeof(plainroot_core_time_of_day_v1), hour, minute, 0, 0};
}

bool valid_picker_value(Kind kind, std::string_view value) {
  return kind == Kind::date_picker ? parse_civil_date(value).has_value()
                                   : parse_wall_time(value).has_value();
}

uint32_t calendar_id(std::string_view calendar) {
  if (calendar.empty()) return PLAINROOT_UI_CALENDAR_GREGORIAN;
  const auto found = std::ranges::find_if(calendars, [&](const auto& item) {
    return item.first == calendar;
  });
  return found == calendars.end() ? UINT32_MAX
                                  : static_cast<uint32_t>(found - calendars.begin());
}

std::string_view calendar_constant(std::string_view calendar) {
  const auto id = calendar_id(calendar);
  return id < calendars.size() ? calendars[id].second : "";
}

uint32_t time_picker_mode(std::string_view mode) {
  return mode == "input" ? PLAINROOT_UI_TIME_PICKER_INPUT : PLAINROOT_UI_TIME_PICKER_DIAL;
}

bool valid_picker(const Node& node) {
  const auto& picker = node.picker;
  if (!valid_numeric_key(picker.binding) || !valid_picker_value(node.kind, node.value) ||
      (!picker.minimum.empty() &&
       (!valid_picker_value(node.kind, picker.minimum) || node.value < picker.minimum)) ||
      (!picker.maximum.empty() &&
       (!valid_picker_value(node.kind, picker.maximum) || node.value > picker.maximum)))
    return false;
  if (node.kind == Kind::date_picker) {
    return (picker.today.empty() || parse_civil_date(picker.today)) &&
        calendar_id(picker.calendar) != UINT32_MAX &&
        (!picker.first_weekday || *picker.first_weekday <= 6) &&
        picker.hour_cycle == 24 && picker.mode.empty() && picker.am_label.empty() &&
        picker.pm_label.empty() && picker.dial_label.empty() && picker.input_label.empty();
  }
  return picker.today.empty() && picker.calendar.empty() && !picker.first_weekday &&
      (picker.hour_cycle == 12 || picker.hour_cycle == 24) &&
      (picker.mode.empty() || picker.mode == "dial" || picker.mode == "input") &&
      valid_label(picker.dial_label) && valid_label(picker.input_label) &&
      ((picker.hour_cycle == 24 && picker.am_label.empty()) || valid_label(picker.am_label)) &&
      ((picker.hour_cycle == 24 && picker.pm_label.empty()) || valid_label(picker.pm_label));
}

plainroot_ui_widget* create_preview_picker(plainroot_ui_context* context, const Node& node) {
  const auto& picker = node.picker;
  plainroot_ui_widget* widget = nullptr;
  plainroot_ui_result_v1 result = PLAINROOT_UI_RESULT_OK;
  if (node.kind == Kind::date_picker) {
    plainroot_ui_date_picker_options_v1 options{};
    options.struct_size = sizeof(options);
    options.has_selected_date = 1;
    options.selected_date = *parse_civil_date(node.value);
    if (const auto today = parse_civil_date(picker.today)) {
      options.has_today = 1;
      options.today = *today;
    }
    if (const auto minimum = parse_civil_date(picker.minimum)) {
      options.has_minimum_date = 1;
      options.minimum_date = *minimum;
    }
    if (const auto maximum = parse_civil_date(picker.maximum)) {
      options.has_maximum_date = 1;
      options.maximum_date = *maximum;
    }
    options.first_day_of_week =
        picker.first_weekday.value_or(PLAINROOT_UI_DATE_PICKER_FIRST_WEEKDAY_LOCALE);
    options.accessible_name = label(node.label);
    widget = plainroot_ui_date_picker_create_v1(context, &options, node.flex);
    if (widget)
      result = plainroot_ui_date_picker_set_calendar_system_v1(widget, calendar_id(picker.calendar));
  } else {
    const plainroot_ui_time_picker_options_v1 options{
        sizeof(options), *parse_wall_time(node.value), picker.hour_cycle == 24,
        time_picker_mode(picker.mode), label(picker.am_label), label(picker.pm_label),
        label(picker.dial_label), label(picker.input_label), label(node.label), nullptr, nullptr};
    widget = plainroot_ui_time_picker_create_v1(context, &options, node.flex);
    const auto minimum = parse_wall_time(picker.minimum);
    const auto maximum = parse_wall_time(picker.maximum);
    if (widget)
      result = plainroot_ui_time_picker_set_bounds_v1(
          widget, minimum ? &*minimum : nullptr, maximum ? &*maximum : nullptr);
  }
  if (result == PLAINROOT_UI_RESULT_OK) return widget;
  (void)plainroot_ui_widget_destroy_subtree_v1(widget);
  return nullptr;
}

}  // namespace plainroot::designer
