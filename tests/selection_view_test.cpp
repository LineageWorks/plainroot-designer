#include "selection_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/render/commands.hpp>
#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace {

using Events = std::vector<std::pair<std::string, double>>;

bool state(const plainroot_ui_widget* widget, uint32_t flag) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK && (info.state & flag);
}

plainroot_ui_rect_v1 bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 result{};
  result.struct_size = sizeof(result);
  (void)plainroot_ui_widget_bounds_v1(widget, &result);
  return result;
}

bool key(plainroot_ui_context* context, uint32_t value) {
  for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    plainroot_ui_event_v1 event{};
    event.struct_size = sizeof(event);
    event.type = type;
    event.key = value;
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK) return false;
  }
  return true;
}

bool option_icons(plainroot_ui_context* context, const plainroot_ui_widget* small,
                  const plainroot_ui_widget* medium, const plainroot_ui_widget* large, bool rtl) {
  plainroot::render::CommandListV2 commands;
  if (!commands.valid() || plainroot_ui_context_emit_v1(context, commands.native_handle()) != PLAINROOT_UI_RESULT_OK)
    return false;
  for (const auto* option : {small, medium, large}) {
    const auto rect = bounds(option);
    float icon_x = -1, label_x = -1;
    for (std::size_t index = 0; index < commands.size(); ++index) {
      plainroot::render::CommandV2 command{};
      if (!commands.get(index, &command)) return false;
      if (command.base.type != PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT || !command.layout ||
          command.base.x < rect.x || command.base.x >= rect.x + rect.width ||
          command.base.y < rect.y || command.base.y >= rect.y + rect.height) continue;
      if (plainroot_render_text_layout_glyph_count(command.layout) == 1) icon_x = command.base.x;
      else label_x = command.base.x;
    }
    if (label_x < 0 || (option == medium ? icon_x >= 0 : icon_x < 0 || (icon_x > label_x) != rtl)) {
      std::cerr << "Button group option icon was missing or in the wrong reading order\n";
      return false;
    }
  }
  return true;
}

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root, const Events& events, bool rtl) {
  using fixture::named;
  constexpr auto selected = PLAINROOT_UI_WIDGET_STATE_SELECTED;
  constexpr auto focused = PLAINROOT_UI_WIDGET_STATE_FOCUSED;
  const auto* radio = named(root, "Density", PLAINROOT_UI_WIDGET_RADIO_GROUP);
  const auto* list = named(root, "Status", PLAINROOT_UI_WIDGET_LIST_BOX);
  const auto* buttons = named(root, "Thumbnail size", PLAINROOT_UI_WIDGET_BUTTON_GROUP);
  const auto* compact = named(radio, "Compact", PLAINROOT_UI_WIDGET_RADIO_BUTTON);
  const auto* comfortable = named(radio, "Comfortable", PLAINROOT_UI_WIDGET_RADIO_BUTTON);
  const auto* fresh = named(list, "New", PLAINROOT_UI_WIDGET_LIST_BOX_OPTION);
  const auto* queued = named(list, "Queued", PLAINROOT_UI_WIDGET_LIST_BOX_OPTION);
  const auto* medium = named(buttons, "Medium", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION);
  const auto* small = named(buttons, "Small", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION);
  const auto* large = named(buttons, "Large", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION);
  if (!state(compact, selected) || !state(queued, selected) || !state(medium, selected) || !events.empty()) {
    std::cerr << "Initial selection or generated roles are missing\n";
    return false;
  }

  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v1(context, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    float phone_group_height = 0;
    for (const auto& [width, height] : sizes) {
      if (!fixture::layout(context, width, height)) return false;
      const auto first = bounds(compact);
      const auto next = bounds(comfortable);
      const auto first_row = bounds(fresh);
      const auto next_row = bounds(queued);
      const auto start = bounds(small);
      const auto end = bounds(large);
      const auto group_height = bounds(buttons).height;
      if (height == 844) phone_group_height = group_height;
      if (height == 1024 && group_height <= phone_group_height) {
        std::cerr << "The flexible button group must grow in a taller viewport\n";
        return false;
      }
      if (std::abs(next.y - first.y - first.height - 8) > 0.1F ||
          std::abs(next_row.y - first_row.y - first_row.height - 3) > 0.1F ||
          start.width <= 0 || end.width <= 0 || (start.x > end.x) != rtl) {
        std::cerr << "Authored spacing or button direction differs at " << width << 'x' << height
                  << " (radio gap " << next.y - first.y - first.height << ", list gap "
                  << next_row.y - first_row.y - first_row.height << ")\n";
        return false;
      }
    }
  }

  if (!option_icons(context, small, medium, large, rtl)) return false;

  if (!key(context, PLAINROOT_UI_KEY_TAB) || !state(compact, focused) ||
      !key(context, PLAINROOT_UI_KEY_DOWN) || !state(comfortable, selected) || state(compact, selected) ||
      !key(context, PLAINROOT_UI_KEY_TAB) || !state(queued, focused) ||
      !key(context, PLAINROOT_UI_KEY_END) || !state(named(list, "Done"), selected) ||
      !key(context, PLAINROOT_UI_KEY_TAB) || !state(medium, focused) ||
      !key(context, rtl ? PLAINROOT_UI_KEY_LEFT : PLAINROOT_UI_KEY_RIGHT) || !state(large, selected) ||
      !key(context, PLAINROOT_UI_KEY_HOME) || !state(small, selected) ||
      !key(context, PLAINROOT_UI_KEY_SPACE)) {
    std::cerr << "Selection group keyboard focus or activation differs\n";
    return false;
  }

  return fixture::layout(context, 390, 844) && state(small, focused) && state(small, selected) &&
      events == Events{{"value_1", 7}, {"value_2", 49}, {"value_3", 20}, {"value_3", -10}};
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
  host.number_changed = [](void* data, std::string_view name, double value) {
    static_cast<Events*>(data)->emplace_back(name, value);
  };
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
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, nullptr, &view,
        error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const auto changed = [](void* data, const char* name, uint32_t size, double value) {
    static_cast<Events*>(data)->emplace_back(std::string_view(name, size), value);
  };
  const auto set = [&](double value) {
    return plainroot_toolkit_lua_view_set_number_v1(view, "value_1", 7, value, nullptr, 0);
  };
  double value = 0;
  const bool passed = plainroot_toolkit_lua_view_set_number_changed_v1(view, changed, &events, nullptr, 0) ==
      PLAINROOT_TOOLKIT_LUA_RESULT_OK && exercise(context.get(), root, events, rtl) &&
      set(8) != PLAINROOT_TOOLKIT_LUA_RESULT_OK && set(7.5) != PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
      state(fixture::named(root, "Comfortable"), PLAINROOT_UI_WIDGET_STATE_SELECTED) &&
      set(2147483647) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
      plainroot_toolkit_lua_view_get_number_v1(view, "value_1", 7, &value, nullptr, 0) ==
          PLAINROOT_TOOLKIT_LUA_RESULT_OK && value == 2147483647 && events.size() == 4 &&
      state(fixture::named(root, "Spacious"), PLAINROOT_UI_WIDGET_STATE_SELECTED);
  if (!passed) {
    std::cerr << "Lua numeric binding value " << value << " and events";
    for (const auto& [binding, selected] : events) std::cerr << ' ' << binding << '=' << selected;
    std::cerr << '\n';
  }
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const bool rtl : {false, true}) {
    if (!run_cpp(rtl)) {
      std::cerr << "C++ selection fixture failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !run_lua(argv[1], rtl)) {
      std::cerr << "Lua selection fixture failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
