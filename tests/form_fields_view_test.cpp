#include "form_fields_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <cmath>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {

using Edits = std::vector<std::pair<std::string, std::string>>;

bool state(const plainroot_ui_widget* widget, uint32_t flag) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK && (info.state & flag);
}

plainroot_ui_rect_v1 bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 rect{};
  rect.struct_size = sizeof(rect);
  (void)plainroot_ui_widget_bounds_v1(widget, &rect);
  return rect;
}

bool tab(plainroot_ui_context* context) {
  for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    const plainroot_ui_event_v1 event{sizeof(event), type, PLAINROOT_UI_KEY_TAB, 0, 0, 0};
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK) return false;
  }
  return true;
}

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root,
              const Edits& edits, const auto& validate) {
  using fixture::named;
  const auto* alias = named(root, "Alias", PLAINROOT_UI_WIDGET_FORM_FIELD);
  const auto* notes = named(root, "Release notes", PLAINROOT_UI_WIDGET_FORM_FIELD);
  const auto* alias_caption = named(alias, "Alias", PLAINROOT_UI_WIDGET_LABEL);
  const auto* notes_caption = named(notes, "Release notes", PLAINROOT_UI_WIDGET_LABEL);
  const auto* single = named(alias, "Alias", PLAINROOT_UI_WIDGET_TEXT_FIELD);
  const auto* multiline = named(notes, "Release notes", PLAINROOT_UI_WIDGET_TEXT_AREA);
  if (!alias || !notes || !alias_caption || !notes_caption || !single || !multiline ||
      !named(alias, "Optional public name", PLAINROOT_UI_WIDGET_LABEL) ||
      !named(notes, "Summarize user-facing changes.\nUse one line per change.", PLAINROOT_UI_WIDGET_RICH_TEXT)) {
    std::cerr << "Generated form roles, accessible names, or supporting text are missing\n";
    return false;
  }
  constexpr auto focused = PLAINROOT_UI_WIDGET_STATE_FOCUSED;
  constexpr auto invalid = PLAINROOT_UI_WIDGET_STATE_INVALID;
  if (!fixture::layout(context, 390, 844) || !tab(context) || !state(single, focused) ||
      !tab(context) || !state(multiline, focused) || state(notes, invalid) ||
      !validate(false) || !state(notes, invalid) || state(alias, invalid)) {
    std::cerr << "Form focus order or required/optional validation differs\n";
    return false;
  }

  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v5 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v5(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v5(context, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto& [width, height] : sizes) {
      if (!fixture::layout(context, width, height) || !state(multiline, focused) || !state(notes, invalid)) {
        std::cerr << "Form focus or validation state changed on resize\n";
        return false;
      }
      const auto first = bounds(alias_caption);
      const auto second = bounds(notes_caption);
      if (std::abs(bounds(single).y - first.y - first.height - 6) > 0.1F ||
          std::abs(bounds(multiline).y - second.y - second.height - 10) > 0.1F) {
        std::cerr << "Form spacing differs at " << width << 'x' << height << '\n';
        return false;
      }
    }
  }

  const std::string too_long(65, 'x');
  if (plainroot_ui_context_insert_text_v1(context, too_long.data(), too_long.size()) != PLAINROOT_UI_RESULT_OK ||
      !edits.empty() || !state(notes, invalid)) {
    std::cerr << "Textarea byte limit must block oversized input\n";
    return false;
  }
  constexpr std::string_view draft = "First change\nSecond change";
  if (plainroot_ui_context_insert_text_v1(context, draft.data(), draft.size()) != PLAINROOT_UI_RESULT_OK ||
      state(notes, invalid) || !validate(true) || edits != Edits{{"value_4", std::string(draft)}}) {
    std::cerr << "An accepted multiline edit must clear validation and notify its binding\n";
    return false;
  }
  auto* input = const_cast<plainroot_ui_widget*>(single);
  if (plainroot_ui_widget_accessibility_perform_action_v1(input, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) !=
      PLAINROOT_UI_RESULT_OK) {
    std::cerr << "Could not return focus to the single-line input\n";
    return false;
  }
  const std::string long_alias(2049, 'z');
  if (plainroot_ui_context_insert_text_v1(context, long_alias.data(), long_alias.size()) != PLAINROOT_UI_RESULT_OK ||
      edits.size() != 1) {
    std::cerr << "Single-line byte limit must block oversized input\n";
    return false;
  }
  return true;
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en",
              rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

bool test_cpp(bool rtl) {
  auto context = context_for(rtl);
  Edits edits;
  plainroot_generated_view::Host host{};
  host.data = &edits;
  host.text_changed = [](void* data, std::string_view binding, std::string_view value) {
    static_cast<Edits*>(data)->emplace_back(binding, value);
  };
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) {
    std::cerr << "Could not mount the C++ form\n";
    return false;
  }
  return exercise(context.get(), root, edits, [&](bool expected) { return plainroot_generated_view::validate(host) == expected; });
}

#ifdef TEST_LUA_EXPORT
bool test_lua(const char* path, bool rtl) {
  auto context = context_for(rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, nullptr, &view, error.data(), error.size()) !=
      PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  Edits edits;
  const auto changed = [](void* data, const char* id, uint32_t id_size, const char* value, uint32_t value_size) {
    static_cast<Edits*>(data)->emplace_back(std::string_view(id, id_size), std::string_view(value, value_size));
  };
  const bool passed = plainroot_toolkit_lua_view_set_string_changed_v1(view, changed, &edits, nullptr, 0) ==
      PLAINROOT_TOOLKIT_LUA_RESULT_OK && exercise(context.get(), root, edits, [&](bool expected) {
        uint32_t valid = 0;
        return plainroot_toolkit_lua_view_validate_v1(view, &valid, error.data(), error.size()) ==
            PLAINROOT_TOOLKIT_LUA_RESULT_OK && (valid != 0) == expected;
      });
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const bool rtl : {false, true}) {
    if (!test_cpp(rtl)) {
      std::cerr << "C++ form field failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !test_lua(argv[1], rtl)) {
      std::cerr << "Lua form field failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
