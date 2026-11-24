#pragma once

#include "design_document.hpp"

#include <plainroot/ui/widgets.h>
#include <plainroot/ui/theme.h>

#include <algorithm>
#include <span>

namespace plainroot::designer {

struct AppearanceOption {
  std::string_view token;
  std::uint32_t value;
  std::string_view cpp_constant;
};

struct ChipFace {
  Kind kind;
  std::uint32_t value;
  std::string_view cpp_constant;
};

inline constexpr std::array chip_faces{
    ChipFace{Kind::assist_chip, PLAINROOT_UI_CHIP_ASSIST, "PLAINROOT_UI_CHIP_ASSIST"},
    ChipFace{Kind::filter_chip, PLAINROOT_UI_CHIP_FILTER, "PLAINROOT_UI_CHIP_FILTER"},
    ChipFace{Kind::suggestion_chip, PLAINROOT_UI_CHIP_SUGGESTION, "PLAINROOT_UI_CHIP_SUGGESTION"},
};

inline const ChipFace* chip_face(Kind kind) {
  const auto face = std::ranges::find(chip_faces, kind, &ChipFace::kind);
  return face == chip_faces.end() ? nullptr : &*face;
}

inline std::uint32_t bundled_icon_id(std::string_view name) {
  return name.size() <= 32
      ? plainroot_ui_icon_from_name_v1(name.data(), static_cast<std::uint32_t>(name.size())) : 0;
}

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
inline constexpr std::array callout_tones{
    APPEARANCE("info", PLAINROOT_UI_COLOR_INFO_V5),
    APPEARANCE("success", PLAINROOT_UI_COLOR_SUCCESS_V5),
    APPEARANCE("warning", PLAINROOT_UI_COLOR_WARNING_V5),
    APPEARANCE("error", PLAINROOT_UI_COLOR_ERROR_V3),
};
inline constexpr std::array divider_orientations{
    APPEARANCE("horizontal", PLAINROOT_UI_AXIS_HORIZONTAL),
    APPEARANCE("vertical", PLAINROOT_UI_AXIS_VERTICAL),
};
inline constexpr std::array progress_shapes{
    APPEARANCE("linear", PLAINROOT_UI_PROGRESS_LINEAR),
    APPEARANCE("circular", PLAINROOT_UI_PROGRESS_CIRCULAR),
};
inline constexpr std::array fab_sizes{
    APPEARANCE("standard", PLAINROOT_UI_FAB_SIZE_STANDARD),
    APPEARANCE("large", PLAINROOT_UI_FAB_SIZE_LARGE),
};
inline constexpr std::array image_fits{
    APPEARANCE("contain", PLAINROOT_UI_IMAGE_FIT_CONTAIN),
    APPEARANCE("cover", PLAINROOT_UI_IMAGE_FIT_COVER),
    APPEARANCE("stretch", PLAINROOT_UI_IMAGE_FIT_STRETCH),
};
inline constexpr std::array icon_colors{
    APPEARANCE("on_surface", PLAINROOT_UI_COLOR_ON_SURFACE_V3),
    APPEARANCE("primary", PLAINROOT_UI_COLOR_PRIMARY_V3),
    APPEARANCE("secondary", PLAINROOT_UI_COLOR_SECONDARY_V3),
    APPEARANCE("error", PLAINROOT_UI_COLOR_ERROR_V3),
};
inline constexpr std::array list_item_variants{
    APPEARANCE("one_line", PLAINROOT_UI_LIST_ITEM_ONE_LINE),
    APPEARANCE("two_line", PLAINROOT_UI_LIST_ITEM_TWO_LINE),
    APPEARANCE("three_line", PLAINROOT_UI_LIST_ITEM_THREE_LINE),
};
#undef APPEARANCE

inline std::string_view appearance_key(Kind kind) {
  if (kind == Kind::label) return "typography";
  if (kind == Kind::button || kind == Kind::split_button) return "style";
  if (kind == Kind::card) return "variant";
  if (kind == Kind::callout) return "tone";
  if (kind == Kind::divider) return "orientation";
  if (kind == Kind::progress_indicator) return "shape";
  if (kind == Kind::fab) return "size";
  if (kind == Kind::image) return "fit";
  if (kind == Kind::icon) return "color";
  if (kind == Kind::list_item) return "variant";
  return {};
}

inline std::span<const AppearanceOption> appearance_options(Kind kind) {
  if (kind == Kind::label) return label_typography;
  if (kind == Kind::button || kind == Kind::split_button) return button_styles;
  if (kind == Kind::card) return card_variants;
  if (kind == Kind::callout) return callout_tones;
  if (kind == Kind::divider) return divider_orientations;
  if (kind == Kind::progress_indicator) return progress_shapes;
  if (kind == Kind::fab) return fab_sizes;
  if (kind == Kind::image) return image_fits;
  if (kind == Kind::icon) return icon_colors;
  if (kind == Kind::list_item) return list_item_variants;
  return {};
}

inline const AppearanceOption* appearance_option(const Node& node) {
  const auto options = appearance_options(node.kind);
  const auto found = std::ranges::find(options, node.appearance, &AppearanceOption::token);
  return found == options.end() ? nullptr : &*found;
}

}  // namespace plainroot::designer
