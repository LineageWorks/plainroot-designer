#pragma once

#include "design_document.hpp"

#include <plainroot/ui/widgets.h>

#include <algorithm>
#include <span>

namespace plainroot::designer {

struct AppearanceOption {
  std::string_view token;
  std::uint32_t value;
  std::string_view cpp_constant;
};

// Tokens match the Lua view schema. Each typography family is ordered large,
// medium, small for the inspector's separate family and size pickers.
#define APPEARANCE(token, constant) AppearanceOption{token, constant, #constant}
inline constexpr std::array label_typography{
    APPEARANCE("display_large", PLAINROOT_UI_LABEL_DISPLAY_LARGE),
    APPEARANCE("display_medium", PLAINROOT_UI_LABEL_DISPLAY_MEDIUM),
    APPEARANCE("display_small", PLAINROOT_UI_LABEL_DISPLAY_SMALL),
    APPEARANCE("headline_large", PLAINROOT_UI_LABEL_HEADLINE_LARGE),
    APPEARANCE("headline_medium", PLAINROOT_UI_LABEL_HEADLINE_MEDIUM),
    APPEARANCE("headline_small", PLAINROOT_UI_LABEL_HEADLINE_SMALL),
    APPEARANCE("title_large", PLAINROOT_UI_LABEL_TITLE_LARGE),
    APPEARANCE("title_medium", PLAINROOT_UI_LABEL_TITLE_MEDIUM),
    APPEARANCE("title_small", PLAINROOT_UI_LABEL_TITLE_SMALL),
    APPEARANCE("body", PLAINROOT_UI_LABEL_BODY),
    APPEARANCE("body_medium", PLAINROOT_UI_LABEL_BODY_MEDIUM),
    APPEARANCE("body_small", PLAINROOT_UI_LABEL_BODY_SMALL),
    APPEARANCE("label_large", PLAINROOT_UI_LABEL_LABEL_LARGE),
    APPEARANCE("label_medium", PLAINROOT_UI_LABEL_LABEL_MEDIUM),
    APPEARANCE("label_small", PLAINROOT_UI_LABEL_LABEL_SMALL),
};
inline constexpr std::array button_styles{
    APPEARANCE("filled", PLAINROOT_UI_BUTTON_STYLE_FILLED),
    APPEARANCE("tonal", PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL),
    APPEARANCE("outlined", PLAINROOT_UI_BUTTON_STYLE_OUTLINED),
    APPEARANCE("elevated", PLAINROOT_UI_BUTTON_STYLE_ELEVATED),
    APPEARANCE("text", PLAINROOT_UI_BUTTON_STYLE_TEXT),
};
inline constexpr std::array card_variants{
    APPEARANCE("filled", PLAINROOT_UI_CARD_FILLED),
    APPEARANCE("outlined", PLAINROOT_UI_CARD_OUTLINED),
    APPEARANCE("elevated", PLAINROOT_UI_CARD_ELEVATED),
};
#undef APPEARANCE

inline std::string_view appearance_key(Kind kind) {
  if (kind == Kind::label) return "typography";
  if (kind == Kind::button) return "style";
  if (kind == Kind::card) return "variant";
  return {};
}

inline std::span<const AppearanceOption> appearance_options(Kind kind) {
  if (kind == Kind::label) return label_typography;
  if (kind == Kind::button) return button_styles;
  if (kind == Kind::card) return card_variants;
  return {};
}

inline const AppearanceOption* appearance_option(const Node& node) {
  const auto options = appearance_options(node.kind);
  const auto found = std::ranges::find(options, node.appearance, &AppearanceOption::token);
  return found == options.end() ? nullptr : &*found;
}

}  // namespace plainroot::designer
