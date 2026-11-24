#pragma once

#include "design_document.hpp"

#include <plainroot/ui/widgets.h>

namespace plainroot::designer {

struct PickerTextProperty {
  std::string_view key;
  std::string PickerProperties::*value;
};

inline constexpr std::array picker_range_properties{
    PickerTextProperty{"minimum", &PickerProperties::minimum},
    PickerTextProperty{"maximum", &PickerProperties::maximum},
};
inline constexpr std::array time_picker_labels{
    PickerTextProperty{"am_label", &PickerProperties::am_label},
    PickerTextProperty{"pm_label", &PickerProperties::pm_label},
    PickerTextProperty{"dial_label", &PickerProperties::dial_label},
    PickerTextProperty{"input_label", &PickerProperties::input_label},
};

std::optional<plainroot_core_civil_date_v1> parse_civil_date(std::string_view text);
std::optional<plainroot_core_time_of_day_v1> parse_wall_time(std::string_view text);
bool valid_picker_value(Kind kind, std::string_view value);
bool valid_picker(const Node& node);
std::string_view calendar_constant(std::string_view calendar);
uint32_t calendar_id(std::string_view calendar);
uint32_t time_picker_mode(std::string_view mode);
plainroot_ui_widget* create_preview_picker(plainroot_ui_context* context, const Node& node);

}  // namespace plainroot::designer
