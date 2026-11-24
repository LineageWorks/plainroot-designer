#include "scroll_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/render/commands.hpp>
#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>

namespace {

bool send_page(plainroot_ui_context* context, uint32_t key, uint32_t modifiers = 0) {
  for (const uint32_t type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    const plainroot_ui_event_v1 input{sizeof(input), type, key, modifiers, 0, 0};
    if (plainroot_ui_context_handle_event_v1(context, &input) != PLAINROOT_UI_RESULT_OK)
      return false;
  }
  return true;
}

plainroot_ui_rect_v1 bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 result{};
  result.struct_size = sizeof(result);
  (void)plainroot_ui_widget_bounds_v1(widget, &result);
  return result;
}

bool reset(plainroot_ui_widget* area) {
  return plainroot_ui_scroll_area_set_offset_v1(area, 0, 0) == PLAINROOT_UI_RESULT_OK;
}

bool has_clipped_content(plainroot_ui_context* context, plainroot_ui_rect_v1 viewport) {
  plainroot::render::CommandListV2 commands;
  if (!commands.valid() || plainroot_ui_context_emit_v1(context, commands.native_handle()) != PLAINROOT_UI_RESULT_OK)
    return false;
  for (size_t i = 0; i < commands.size(); ++i) {
    plainroot::render::CommandV2 command{};
    if (!commands.get(i, &command)) return false;
    const auto& base = command.base;
    if (base.has_clip && base.clip_width > 0 && base.clip_height > 0 &&
        base.clip_x >= viewport.x && base.clip_y >= viewport.y &&
        base.clip_x + base.clip_width <= viewport.x + viewport.width &&
        base.clip_y + base.clip_height <= viewport.y + viewport.height)
      return true;
  }
  return false;
}

bool exercise_scrolling(plainroot_ui_context* context, const plainroot_ui_widget* root) {
  constexpr auto scroll = PLAINROOT_UI_WIDGET_SCROLL_AREA;
  auto* large = const_cast<plainroot_ui_widget*>(fixture::named(root, "Large canvas", scroll));
  auto* wide = const_cast<plainroot_ui_widget*>(fixture::named(root, "Wide inventory", scroll));
  const auto* empty = fixture::named(root, "Empty track", scroll);
  const auto* content = fixture::named(root, "Canvas content", PLAINROOT_UI_WIDGET_LABEL);
  const plainroot_ui_widget* stack = nullptr;
  if (!large || !wide || !empty || !content ||
      plainroot_ui_widget_accessibility_child_at_v1(root, 1, &stack) != PLAINROOT_UI_RESULT_OK ||
      fixture::named(stack, "Wide inventory", scroll) != wide)
    return false;
  auto* vertical = const_cast<plainroot_ui_widget*>(stack);
  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  for (const auto& [width, height] : sizes) {
    if (!reset(large) || !reset(vertical) || !reset(wide) || !fixture::layout(context, width, height))
      return false;
    if (plainroot_ui_widget_accessibility_perform_action_v1(const_cast<plainroot_ui_widget*>(empty),
          PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) != PLAINROOT_UI_RESULT_INVALID_ARGUMENT)
      return false;
    const auto viewport = bounds(large);
    if (viewport.height != 144 || bounds(content).width != 1800 || !has_clipped_content(context, viewport) ||
        !fixture::activate(root, "Large canvas", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, scroll))
      return false;
    float x = 0, y = 0;
    if (!send_page(context, PLAINROOT_UI_KEY_PAGE_DOWN) ||
        plainroot_ui_scroll_area_get_offset_v1(large, &x, &y) != PLAINROOT_UI_RESULT_OK ||
        x != 0 || y <= 0)
      return false;
    const float previous_y = y;
    if (!send_page(context, PLAINROOT_UI_KEY_PAGE_DOWN, PLAINROOT_UI_MODIFIER_SHIFT) ||
        plainroot_ui_scroll_area_get_offset_v1(large, &x, &y) != PLAINROOT_UI_RESULT_OK ||
        x <= 0 || y != previous_y ||
        !fixture::activate(root, "Wide inventory", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, scroll) ||
        !send_page(context, PLAINROOT_UI_KEY_PAGE_DOWN) ||
        plainroot_ui_scroll_area_get_offset_v1(wide, &x, &y) != PLAINROOT_UI_RESULT_OK ||
        x <= 0 || y != 0 || !fixture::layout(context, width, height))
      return false;
    const auto strip = bounds(wide);
    if (plainroot_ui_context_handle_scroll_v1(context, strip.x + strip.width * 0.5F,
          strip.y + 10, 0, 64) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_scroll_area_get_offset_v1(vertical, &x, &y) != PLAINROOT_UI_RESULT_OK ||
        x != 0 || y <= 0)
      return false;
  }
  return true;
}

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root) {
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v5 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v5(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v5(context, &theme) != PLAINROOT_UI_RESULT_OK ||
        !exercise_scrolling(context, root)) {
      std::cerr << "Scroll fixture failed with theme preset " << preset << '\n';
      return false;
    }
  }
  return true;
}

bool run_cpp(const char* language, uint32_t direction) {
  fixture::Context context(plainroot::designer::create_context(language, direction), plainroot_ui_context_destroy);
  plainroot_generated_view::Host host{};
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root);
}

#ifdef TEST_LUA_EXPORT
bool run_lua(const char* path, const char* language, uint32_t direction) {
  fixture::Context context(plainroot::designer::create_context(language, direction), plainroot_ui_context_destroy);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options, &view,
        error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const bool passed = exercise(context.get(), plainroot_toolkit_lua_view_get_root_v1(view));
  (void)plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0);
  return passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const auto& [language, direction] : {std::pair{"en", PLAINROOT_UI_TEXT_LTR}, {"ar", PLAINROOT_UI_TEXT_RTL}}) {
    if (!run_cpp(language, direction)) {
      std::cerr << "C++ scroll layout or input failed for " << language << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !run_lua(argv[1], language, direction)) {
      std::cerr << "Lua scroll layout or input failed for " << language << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
