#include "code_block_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/render/commands.hpp>
#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <cmath>
#include <iostream>

namespace {

constexpr std::string_view name = "Source excerpt";
constexpr std::string_view localized_name = "مقتطف المصدر";
constexpr std::string_view source =
    "int main() {\n    // Café — مثال\n"
    "    print(\"A long literal that should stay on the same line even when the surrounding application is narrow.\");\n"
    "    return 0;\n}\n";

std::string_view translate(std::string_view message, std::string_view context) {
  return message == name && context == "Designer widget 2" ? localized_name : message;
}

plainroot_ui_rect_v1 bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 rect{};
  rect.struct_size = sizeof(rect);
  (void)plainroot_ui_widget_bounds_v1(widget, &rect);
  return rect;
}

bool key(plainroot_ui_context* context, uint32_t symbol, uint32_t modifiers = 0) {
  for (const uint32_t type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    const plainroot_ui_event_v1 event{sizeof(event), type, symbol, modifiers, 0, 0};
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK) return false;
  }
  return true;
}

bool exercise(plainroot_ui_context* context, plainroot_ui_widget* root, bool rtl) {
  const auto caption = rtl ? localized_name : name;
  auto* block = const_cast<plainroot_ui_widget*>(fixture::named(root, caption, PLAINROOT_UI_WIDGET_SCROLL_AREA));
  plainroot_ui_widget* text = nullptr;
  if (!block || plainroot_ui_code_block_get_text_widget_v1(block, &text) != PLAINROOT_UI_RESULT_OK ||
      fixture::named(block, source, PLAINROOT_UI_WIDGET_RICH_TEXT) != text) {
    std::cerr << "Missing code block, caption, or exact source\n";
    return false;
  }

  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v5 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v5(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v5(context, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    float content_height_at_full_size = 0;
    for (const auto& [width, height] : sizes) {
      if (plainroot_ui_scroll_area_set_offset_v1(block, 0, 0) != PLAINROOT_UI_RESULT_OK ||
          !fixture::layout(context, width, height)) return false;
      const auto frame = bounds(block);
      const auto content = bounds(text);
      // The phone profile uses the shared compact typography scale.
      const float normalized_height = width == 390 && theme.base.base.base.base.font_size == 16.0F
          ? content.height * (16.0F / 14.0F) : content.height;
      if (content_height_at_full_size == 0) content_height_at_full_size = normalized_height;
      plainroot::render::CommandListV2 commands;
      const auto emitted = commands.valid() ? plainroot_ui_context_emit_v1(context, commands.native_handle())
                                            : PLAINROOT_UI_RESULT_OUT_OF_MEMORY;
      const auto focus = plainroot_ui_widget_accessibility_perform_action_v1(block, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
      if (std::abs(frame.width - std::min(width, 520)) > 0.1F || frame.height <= 0 ||
          frame.height >= content.height || std::abs(normalized_height - content_height_at_full_size) > 0.1F ||
          content.width <= frame.width || content.x != frame.x ||
          emitted != PLAINROOT_UI_RESULT_OK || focus != PLAINROOT_UI_RESULT_OK) {
        std::cerr << "Invalid frame, clipping, or focus at width " << width << ": "
                  << frame.width << 'x' << frame.height << " vs " << content.width << 'x'
                  << content.height << " (normalized height " << normalized_height << "), x="
                  << frame.x << '/' << content.x << ", emit=" << emitted << ", focus=" << focus << '\n';
        return false;
      }
      float x = 0.0F, y = 0.0F;
      if (!key(context, PLAINROOT_UI_KEY_PAGE_DOWN) ||
          !key(context, PLAINROOT_UI_KEY_PAGE_DOWN, PLAINROOT_UI_MODIFIER_SHIFT) ||
          plainroot_ui_scroll_area_get_offset_v1(block, &x, &y) != PLAINROOT_UI_RESULT_OK ||
          x <= 0 || y <= 0) {
        std::cerr << "Expected two-axis keyboard scrolling at width " << width << '\n';
        return false;
      }
    }
  }

  if (plainroot_ui_scroll_area_set_offset_v1(block, 0, 0) != PLAINROOT_UI_RESULT_OK ||
      !fixture::layout(context, 390, 844)) return false;
  const auto origin = bounds(text);
  for (const uint32_t type : {PLAINROOT_UI_EVENT_POINTER_DOWN, PLAINROOT_UI_EVENT_POINTER_UP}) {
    const plainroot_ui_event_v1 event{sizeof(event), type, 0, 0, origin.x + 1, origin.y + 8};
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK) return false;
  }
  std::array<char, 16> copied{};
  size_t count = 0;
  const bool selected = key(context, PLAINROOT_UI_KEY_RIGHT, PLAINROOT_UI_MODIFIER_SHIFT) &&
      plainroot_ui_rich_text_get_selection_v1(text, copied.data(), copied.size(), &count) == PLAINROOT_UI_RESULT_OK &&
      std::string_view(copied.data(), count) == "i";
  if (!selected) std::cerr << "Expected the first source character in the selection, length " << count << '\n';
  return selected && plainroot_ui_context_insert_text_v1(context, "edited", 6) == PLAINROOT_UI_RESULT_OK &&
      fixture::named(block, source, PLAINROOT_UI_WIDGET_RICH_TEXT) == text;
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en",
      rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR), plainroot_ui_context_destroy};
}

bool run_cpp(bool rtl) {
  auto context = context_for(rtl);
  plainroot_generated_view::Host host{};
  if (rtl) host.translate = [](void*, std::string_view message, std::string_view context) {
    return translate(message, context);
  };
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, rtl);
}

#ifdef TEST_LUA_EXPORT
bool run_lua(const char* path, bool rtl) {
  auto context = context_for(rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  if (rtl) options.translate = [](void*, const char* message, uint32_t size, const char* context, uint32_t context_size,
                                 uint32_t* translated_size) {
    const auto translated = translate({message, size}, context ? std::string_view(context, context_size) : std::string_view{});
    *translated_size = static_cast<uint32_t>(translated.size());
    return translated.data();
  };
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options, &view,
        error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const bool passed = exercise(context.get(), root, rtl);
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const bool rtl : {false, true}) {
    if (!run_cpp(rtl)) {
      std::cerr << "C++ code block failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !run_lua(argv[1], rtl)) {
      std::cerr << "Lua code block failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
