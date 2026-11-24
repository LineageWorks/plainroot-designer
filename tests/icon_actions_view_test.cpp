#include "icon_actions_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/render/commands.hpp>
#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <cmath>
#include <iostream>
#include <vector>

namespace {

struct Events {
  std::vector<std::string> actions;
  unsigned toggles = 0;
  bool checked = true;
  void toggle(std::string_view id, bool value) {
    if (id == "value_2") {
      ++toggles;
      checked = value;
    }
  }
};

bool near(float actual, float expected) { return std::abs(actual - expected) < 0.1F; }

plainroot_ui_rect_v1 bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 rect{};
  rect.struct_size = sizeof(rect);
  (void)plainroot_ui_widget_bounds_v1(widget, &rect);
  return rect;
}

plainroot_ui_accessibility_info_v1 accessibility(const plainroot_ui_widget* widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  (void)plainroot_ui_widget_accessibility_v1(widget, &info);
  return info;
}

std::string_view description(const plainroot_ui_widget* widget) {
  const auto info = accessibility(widget);
  return info.description_utf8 ? std::string_view(info.description_utf8, info.description_length) : std::string_view{};
}

bool key(plainroot_ui_context* context, uint32_t symbol) {
  for (const uint32_t type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    const plainroot_ui_event_v1 event{sizeof(event), type, symbol, 0, 0, 0};
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK) return false;
  }
  return true;
}

bool label_order(plainroot_ui_context* context, const plainroot_ui_widget* extended, bool rtl) {
  plainroot::render::CommandListV2 commands;
  if (!commands.valid() || plainroot_ui_context_emit_v1(context, commands.native_handle()) != PLAINROOT_UI_RESULT_OK)
    return false;
  const auto rect = bounds(extended);
  float icon_x = -1, label_x = -1;
  for (size_t index = 0; index < commands.size(); ++index) {
    plainroot::render::CommandV2 command{};
    if (!commands.get(index, &command)) return false;
    if (command.base.type != PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT || !command.layout ||
        command.base.y < rect.y || command.base.y >= rect.y + rect.height) continue;
    if (plainroot_render_text_layout_glyph_count(command.layout) == 1) icon_x = command.base.x;
    else label_x = command.base.x;
  }
  return icon_x >= 0 && label_x >= 0 && (rtl ? label_x < icon_x : icon_x < label_x);
}

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root, Events& events, bool rtl) {
  constexpr std::array names{"Go back", "Favorite document", "Create item", "Create project", "Create document", "Write notes"};
  std::array<const plainroot_ui_widget*, names.size()> buttons{};
  for (std::size_t index = 0; index < names.size(); ++index) {
    buttons[index] = fixture::named(root, names[index], PLAINROOT_UI_WIDGET_BUTTON);
    if (!buttons[index]) return false;
  }
  if (description(buttons[0]) != "Return to the previous view" || description(buttons[1]) != "One favorite group" ||
      (accessibility(buttons[1]).state & PLAINROOT_UI_WIDGET_STATE_CHECKED) == 0) return false;
  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v5 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v5(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v5(context, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto& [width, height] : sizes) {
      if (!fixture::layout(context, width, height) || !label_order(context, buttons[4], rtl)) return false;
      const std::array expected_heights{40.0F, 40.0F, 56.0F, 96.0F, 56.0F, 56.0F};
      for (size_t idx = 0; idx < buttons.size(); ++idx) {
        const auto rect = bounds(buttons[idx]);
        if (!near(rect.height, expected_heights[idx]) ||
            (idx < 4 ? !near(rect.width, rect.height) : rect.width <= rect.height || rect.width >= width)) return false;
      }
    }
  }
  for (std::size_t index = 0; index < buttons.size(); ++index) {
    if (!key(context, PLAINROOT_UI_KEY_TAB) ||
        (accessibility(buttons[index]).state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) == 0 ||
        !key(context, index % 2 == 0 ? PLAINROOT_UI_KEY_ENTER : PLAINROOT_UI_KEY_SPACE) ||
        !fixture::layout(context, 390, 844)) return false;
  }
  const std::vector<std::string> expected{"nav.back", "item.create", "project.create", "doc.create", "notes.write"};
  if (events.actions != expected || events.toggles != 1 || events.checked ||
      (accessibility(buttons[1]).state & PLAINROOT_UI_WIDGET_STATE_CHECKED) != 0) return false;
  const auto point = bounds(buttons[0]);
  for (const uint32_t type : {PLAINROOT_UI_EVENT_POINTER_DOWN, PLAINROOT_UI_EVENT_POINTER_UP}) {
    const plainroot_ui_event_v1 event{sizeof(event), type, 0, 0, point.x + point.width / 2, point.y + point.height / 2};
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK ||
        !fixture::layout(context, 390, 844)) return false;
  }
  return events.actions.size() == expected.size() + 1 && events.actions.back() == "nav.back";
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en",
      rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR), plainroot_ui_context_destroy};
}

bool run_cpp(bool rtl) {
  auto context = context_for(rtl);
  Events events;
  plainroot_generated_view::Host host{};
  host.data = &events;
  host.action = [](void* data, std::string_view action) { static_cast<Events*>(data)->actions.emplace_back(action); };
  host.toggle_changed = [](void* data, std::string_view id, bool value) { static_cast<Events*>(data)->toggle(id, value); };
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, events, rtl);
}

#ifdef TEST_LUA_EXPORT
bool run_lua(const char* path, bool rtl) {
  auto context = context_for(rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  Events events;
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.user_data = &events;
  options.action = [](void* data, const char* key, uint32_t length) {
    static_cast<Events*>(data)->actions.emplace_back(key, length);
  };
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options, &view,
        error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const auto changed = [](void* data, const char* id, uint32_t size, uint32_t checked) {
    static_cast<Events*>(data)->toggle({id, size}, checked != 0);
  };
  uint32_t checked = 1;
  const bool passed = plainroot_toolkit_lua_view_set_boolean_changed_v1(view, changed, &events, nullptr, 0) ==
      PLAINROOT_TOOLKIT_LUA_RESULT_OK && exercise(context.get(), root, events, rtl) &&
      plainroot_toolkit_lua_view_get_boolean_v1(view, "value_2", 7, &checked, nullptr, 0) ==
          PLAINROOT_TOOLKIT_LUA_RESULT_OK && checked == 0 &&
      plainroot_toolkit_lua_view_reset_binding_v1(view, "value_2", 7, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
      (accessibility(fixture::named(root, "Favorite document", PLAINROOT_UI_WIDGET_BUTTON)).state &
          PLAINROOT_UI_WIDGET_STATE_CHECKED) != 0;
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (uint32_t id = 1; id < PLAINROOT_UI_ICON_COUNT; ++id) {
    const auto* name = plainroot_ui_icon_name_v1(id);
    if (!name || plainroot_ui_icon_from_name_v1(name, static_cast<uint32_t>(std::string_view(name).size())) != id)
      return 1;
  }
  if (plainroot_ui_icon_name_v1(0) || plainroot_ui_icon_from_name_v1("missing", 7) != 0) return 1;
  for (const bool rtl : {false, true}) {
    if (!run_cpp(rtl)) {
      std::cerr << "C++ icon actions failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !run_lua(argv[1], rtl)) {
      std::cerr << "Lua icon actions failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
