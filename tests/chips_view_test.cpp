#include "chips_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/render/commands.hpp>
#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {

struct Events {
  std::vector<std::string> actions;
  std::vector<std::pair<std::string, bool>> toggles;
};

plainroot_ui_rect_v1 bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 rect{};
  rect.struct_size = sizeof(rect);
  (void)plainroot_ui_widget_bounds_v1(widget, &rect);
  return rect;
}

bool selected(const plainroot_ui_widget* chip, bool wanted) {
  uint32_t checked = 0;
  return plainroot_ui_chip_get_selected_v1(chip, &checked) == PLAINROOT_UI_RESULT_OK && (checked != 0) == wanted;
}

bool key(plainroot_ui_context* context, uint32_t code) {
  for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    const plainroot_ui_event_v1 event{sizeof(event), type, code, 0, 0, 0};
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK) return false;
  }
  return true;
}

bool click(plainroot_ui_context* context, const plainroot_ui_rect_v1& rect, float x) {
  for (const auto type : {PLAINROOT_UI_EVENT_POINTER_DOWN, PLAINROOT_UI_EVENT_POINTER_UP}) {
    const plainroot_ui_event_v1 event{sizeof(event), type, 0, 0, x, rect.y + rect.height / 2};
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK ||
        !fixture::layout(context, 390, 844)) return false;
  }
  return true;
}

bool glyph(plainroot_ui_context* context, const plainroot_ui_widget* chip, bool expected, bool left) {
  plainroot::render::CommandListV2 commands;
  if (!commands.valid() || plainroot_ui_context_emit_v1(context, commands.native_handle()) != PLAINROOT_UI_RESULT_OK)
    return false;
  const auto rect = bounds(chip);
  float icon = -1, label = -1;
  for (std::size_t i = 0; i < commands.size(); ++i) {
    plainroot::render::CommandV2 command{};
    if (!commands.get(i, &command)) return false;
    if (command.base.type != PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT || !command.layout ||
        command.base.x < rect.x || command.base.x >= rect.x + rect.width ||
        command.base.y < rect.y || command.base.y >= rect.y + rect.height) continue;
    uint32_t size = 0;
    const auto* text = plainroot_render_text_layout_utf8(command.layout, &size);
    if (!text) return false;
    if (size == 3 && plainroot_render_text_layout_glyph_count(command.layout) == 1) {
      plainroot_render_text_glyph_v1 glyph_info{};
      glyph_info.struct_size = sizeof(glyph_info);
      if (!plainroot_render_text_layout_glyph_v1(command.layout, 0, &glyph_info) || glyph_info.glyph_id == 0)
        return false;
      icon = command.base.x;
    } else if (size > 3) {
      label = command.base.x;
    }
  }
  return label >= 0 && (expected ? icon >= 0 && (icon < label) == left : icon < 0);
}

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root, const Events& events, bool rtl) {
  constexpr std::array names{"Get directions", "Open now", "Try nearby", "Review group", "With parking"};
  std::array<const plainroot_ui_widget*, names.size()> chips{};
  for (std::size_t i = 0; i < names.size(); ++i) {
    chips[i] = fixture::named(root, names[i], PLAINROOT_UI_WIDGET_CHIP);
    if (!chips[i]) return false;
  }

  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v5 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v5(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v5(context, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto& [width, height] : sizes)
      if (!fixture::layout(context, width, height) || !selected(chips[1], true) || !selected(chips[4], true) ||
          !glyph(context, chips[1], true, !rtl) || !glyph(context, chips[3], true, rtl) ||
          !glyph(context, chips[4], false, false)) {
        std::cerr << "Chip glyphs or authored selection differ at " << width << 'x' << height << '\n';
        return false;
      }
  }

  const auto focus = [&](std::size_t index) {
    return fixture::activate(root, names[index], PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, PLAINROOT_UI_WIDGET_CHIP);
  };
  if (!fixture::layout(context, 390, 844) ||
      !focus(0) || !key(context, PLAINROOT_UI_KEY_ENTER) ||
      !focus(1) || !key(context, PLAINROOT_UI_KEY_SPACE) || !selected(chips[1], false) ||
      !focus(2) || !key(context, PLAINROOT_UI_KEY_ENTER) ||
      !focus(3) || !key(context, PLAINROOT_UI_KEY_DELETE) || !key(context, PLAINROOT_UI_KEY_BACKSPACE))
    return false;
  const auto rect = bounds(chips[3]);
  if (!click(context, rect, rtl ? rect.x + rect.width - 16 : rect.x + 16) || events.actions.size() != 4 ||
      !click(context, rect, rtl ? rect.x + 24 : rect.x + rect.width - 24) ||
      events.actions != std::vector<std::string>{"guide.open", "search.nearby", "tag.remove", "tag.remove", "tag.remove"} ||
      events.toggles != std::vector<std::pair<std::string, bool>>{{"value_2", false}})
    return false;

  // The host accepts a removal request by updating its view.
  return plainroot_ui_widget_destroy_subtree_v1(const_cast<plainroot_ui_widget*>(chips[3])) == PLAINROOT_UI_RESULT_OK &&
      fixture::layout(context, 390, 844) && !fixture::named(root, names[3]) && selected(chips[4], true);
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en",
              rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

bool test_cpp(bool rtl) {
  auto context = context_for(rtl);
  plainroot_generated_view::Host host{};
  Events events;
  host.data = &events;
  host.action = [](void* data, std::string_view action) { static_cast<Events*>(data)->actions.emplace_back(action); };
  host.toggle_changed = [](void* data, std::string_view binding, bool selected) {
    static_cast<Events*>(data)->toggles.emplace_back(binding, selected);
  };
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, events, rtl);
}

#ifdef TEST_LUA_EXPORT
bool test_lua(const char* path, bool rtl) {
  auto context = context_for(rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  Events events;
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.user_data = &events;
  options.action = [](void* data, const char* id, uint32_t length) {
    static_cast<Events*>(data)->actions.emplace_back(id, length);
  };
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options, &view, error.data(), error.size()) !=
      PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const auto changed = [](void* data, const char* id, uint32_t length, uint32_t checked) {
    static_cast<Events*>(data)->toggles.emplace_back(std::string_view(id, length), checked != 0);
  };
  uint32_t checked = 1;
  const bool passed = plainroot_toolkit_lua_view_set_boolean_changed_v1(view, changed, &events, nullptr, 0) ==
      PLAINROOT_TOOLKIT_LUA_RESULT_OK && exercise(context.get(), root, events, rtl) &&
      plainroot_toolkit_lua_view_get_boolean_v1(view, "value_2", 7, &checked, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
      checked == 0 && plainroot_toolkit_lua_view_set_boolean_v1(view, "value_2", 7, 1, nullptr, 0) ==
          PLAINROOT_TOOLKIT_LUA_RESULT_OK && selected(fixture::named(root, "Open now", PLAINROOT_UI_WIDGET_CHIP), true) &&
      events.toggles.size() == 1;
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const bool rtl : {false, true}) {
    if (!test_cpp(rtl)) {
      std::cerr << "C++ chips failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !test_lua(argv[1], rtl)) {
      std::cerr << "Lua chips failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
