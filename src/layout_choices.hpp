#pragma once

#include "component_appearance.hpp"

namespace plainroot::designer {

inline constexpr std::array alignment_options{
    AppearanceOption{"stretch", PLAINROOT_UI_ALIGN_STRETCH, "PLAINROOT_UI_ALIGN_STRETCH"},
    AppearanceOption{"start", PLAINROOT_UI_ALIGN_START, "PLAINROOT_UI_ALIGN_START"},
    AppearanceOption{"center", PLAINROOT_UI_ALIGN_CENTER, "PLAINROOT_UI_ALIGN_CENTER"},
    AppearanceOption{"end", PLAINROOT_UI_ALIGN_END, "PLAINROOT_UI_ALIGN_END"},
};
inline constexpr std::array axis_options{
    AppearanceOption{"vertical", PLAINROOT_UI_AXIS_VERTICAL, "PLAINROOT_UI_AXIS_VERTICAL"},
    AppearanceOption{"horizontal", PLAINROOT_UI_AXIS_HORIZONTAL, "PLAINROOT_UI_AXIS_HORIZONTAL"},
};

struct LayoutChoice {
  Kind kind;
  std::string_view key;
  std::string Node::*value;
  std::span<const AppearanceOption> options;
  std::size_t default_index = 0;

  const AppearanceOption* selected(const Node& node) const {
    const auto& token = node.*value;
    if (token.empty()) return &options[default_index];
    const auto found = std::ranges::find(options, token, &AppearanceOption::token);
    return found == options.end() ? nullptr : &*found;
  }

  void set(Node& node, const AppearanceOption& option) const {
    node.*value = option.token == options[default_index].token ? std::string_view{} : option.token;
  }

  bool set_token(Node& node, std::string_view token) const {
    const auto found = std::ranges::find(options, token, &AppearanceOption::token);
    if (found == options.end()) return false;
    node.*value = found->token;
    return true;
  }
};

inline constexpr LayoutChoice horizontal_alignment{
    Kind::alignment, "horizontal", &Node::horizontal_alignment, alignment_options};
inline constexpr LayoutChoice vertical_alignment{
    Kind::alignment, "vertical", &Node::vertical_alignment, alignment_options};
inline constexpr LayoutChoice compact_axis{
    Kind::adaptive_box, "compact_axis", &Node::compact_axis, axis_options};
inline constexpr LayoutChoice expanded_axis{
    Kind::adaptive_box, "expanded_axis", &Node::expanded_axis, axis_options, 1};
inline constexpr std::array layout_choices{horizontal_alignment, vertical_alignment, compact_axis, expanded_axis};

}  // namespace plainroot::designer
