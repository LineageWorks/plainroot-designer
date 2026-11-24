#pragma once

#include "component_appearance.hpp"

#include <plainroot/ui/content.h>

namespace plainroot::designer {

inline constexpr std::array rich_text_styles{
    AppearanceOption{"", 0, "0"},
    AppearanceOption{"bold", PLAINROOT_UI_RICH_TEXT_BOLD, "PLAINROOT_UI_RICH_TEXT_BOLD"},
    AppearanceOption{"italic", PLAINROOT_UI_RICH_TEXT_ITALIC, "PLAINROOT_UI_RICH_TEXT_ITALIC"},
    AppearanceOption{"bold_italic", PLAINROOT_UI_RICH_TEXT_BOLD | PLAINROOT_UI_RICH_TEXT_ITALIC,
                     "PLAINROOT_UI_RICH_TEXT_BOLD | PLAINROOT_UI_RICH_TEXT_ITALIC"},
    AppearanceOption{"underline", PLAINROOT_UI_RICH_TEXT_UNDERLINE, "PLAINROOT_UI_RICH_TEXT_UNDERLINE"},
    AppearanceOption{"strikethrough", PLAINROOT_UI_RICH_TEXT_STRIKETHROUGH, "PLAINROOT_UI_RICH_TEXT_STRIKETHROUGH"},
    AppearanceOption{"code", PLAINROOT_UI_RICH_TEXT_CODE, "PLAINROOT_UI_RICH_TEXT_CODE"},
};

inline const AppearanceOption* rich_text_style(std::string_view token) {
  const auto found = std::ranges::find(rich_text_styles, token, &AppearanceOption::token);
  return found == rich_text_styles.end() ? nullptr : &*found;
}

inline bool valid_rich_spans(const std::vector<RichSpan>& spans) {
  if (spans.empty() || spans.size() > maximum_rich_spans) return false;
  std::size_t bytes = 0;
  for (auto span = spans.begin(); span != spans.end(); ++span) {
    if (span->id.empty() || !valid_numeric_key(span->id) ||
        std::ranges::find(spans.begin(), span, span->id, &RichSpan::id) != span ||
        !valid_paragraph_text(span->text) || !rich_text_style(span->style) ||
        (!span->action.empty() && !valid_action_id(span->action)))
      return false;
    bytes += span->text.size();
  }
  return bytes <= maximum_value_bytes;
}

}  // namespace plainroot::designer
