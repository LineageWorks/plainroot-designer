#include "navigation_drawer.hpp"
#include "ui_fixture.hpp"

#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>
#include <string>
#include <vector>

namespace {

using Actions = std::vector<std::string>;

bool state(const plainroot_ui_widget* widget, std::uint32_t flag) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK && (info.state & flag) != 0;
}

plainroot_ui_rect_v1 bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 result{};
  result.struct_size = sizeof(result);
  (void)plainroot_ui_widget_bounds_v1(widget, &result);
  return result;
}

bool key(plainroot_ui_context* context, std::uint32_t value) {
  for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    plainroot_ui_event_v1 event{};
    event.struct_size = sizeof(event);
    event.type = type;
    event.key = value;
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK) return false;
  }
  return true;
}

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root, const Actions& actions, bool rtl) {
  constexpr auto drawer_role = PLAINROOT_UI_WIDGET_LIST_BOX;
  constexpr auto item_role = PLAINROOT_UI_WIDGET_NAVIGATION_DRAWER_ITEM;
  constexpr auto selected = PLAINROOT_UI_WIDGET_STATE_SELECTED;
  constexpr auto focused = PLAINROOT_UI_WIDGET_STATE_FOCUSED;
  const auto* drawer = fixture::named(root, "Primary navigation", drawer_role);
  const auto* rail = fixture::named(root, "Compact navigation", drawer_role);
  const auto* home = fixture::named(drawer, "Home", item_role);
  const auto* settings = fixture::named(drawer, "Settings", item_role);
  const auto* rail_home = fixture::named(rail, "Home", item_role);
  const auto* rail_settings = fixture::named(rail, "Settings", item_role);
  if (!actions.empty() || !drawer || !rail || !home || !settings || !rail_home || !rail_settings ||
      !state(home, selected) || state(settings, selected) || state(rail_home, selected) || !state(rail_settings, selected))
    return false;
  if (!fixture::layout(context, 390, 844) ||
      plainroot_ui_widget_accessibility_perform_action_v1(
          const_cast<plainroot_ui_widget*>(home), PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)
          != PLAINROOT_UI_RESULT_OK ||
      !key(context, PLAINROOT_UI_KEY_END) || !state(settings, focused) || !state(home, selected) || !actions.empty() ||
      !key(context, PLAINROOT_UI_KEY_ENTER) || state(home, selected) || !state(settings, selected) ||
      actions != Actions{"route.settings"}) return false;
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v1(context, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto& [width, height] : {std::pair{390, 844}, {768, 1024}, {1366, 768}}) {
      if (!fixture::layout(context, width, height) || !state(settings, focused) || !state(settings, selected))
        return false;
      const auto d = bounds(drawer);
      const auto n = bounds(rail);
      const auto pane = bounds(fixture::named(root, "Pane", PLAINROOT_UI_WIDGET_LABEL));
      if (d.width <= n.width || n.width <= 0 || pane.width <= 0 ||
          (rtl ? n.x < pane.x + pane.width : n.x + n.width > pane.x)) return false;
    }
  }
  if (!key(context, PLAINROOT_UI_KEY_HOME) || !state(home, focused) ||
      !key(context, PLAINROOT_UI_KEY_SPACE) || !state(home, selected) ||
      actions != Actions{"route.settings", "route.workspace"}) return false;
  return fixture::activate(rail, "Home", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT, item_role) &&
      state(rail_home, selected) && actions == Actions{"route.settings", "route.workspace", "route.workspace"};
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en", rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

bool run_cpp(bool rtl) {
  Actions actions;
  plainroot_generated_view::Host host{};
  host.data = &actions;
  host.action = [](void* data, std::string_view name) { static_cast<Actions*>(data)->emplace_back(name); };
  const auto context = context_for(rtl);
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, actions, rtl);
}

#ifdef TEST_LUA_EXPORT
bool run_lua(const char* path, bool rtl) {
  Actions actions;
  const auto context = context_for(rtl);
  auto* parent = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!parent || plainroot_ui_context_set_root_v1(context.get(), parent) != PLAINROOT_UI_RESULT_OK) return false;
  const std::array definitions{
      plainroot_toolkit_lua_action_definition_v1{sizeof(plainroot_toolkit_lua_action_definition_v1),
          "route.workspace", 15, nullptr, 0},
      plainroot_toolkit_lua_action_definition_v1{sizeof(plainroot_toolkit_lua_action_definition_v1),
          "route.settings", 14, nullptr, 0},
  };
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.user_data = &actions;
  options.action_event = [](void* data, const plainroot_toolkit_lua_action_event_v1* event) {
    static_cast<Actions*>(data)->emplace_back(event->action_id_utf8, event->action_id_length);
  };
  options.action_definitions = definitions.data();
  options.action_definition_count = 1;
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), parent, path, &options, &view, error.data(), error.size()) ==
          PLAINROOT_TOOLKIT_LUA_RESULT_OK || view || !std::string_view(error.data()).contains("route.settings"))
    return false;
  options.action_definition_count = definitions.size();
  if (plainroot_toolkit_lua_view_create_v1(context.get(), parent, path, &options, &view, error.data(), error.size()) !=
      PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const bool passed = exercise(context.get(), plainroot_toolkit_lua_view_get_root_v1(view), actions, rtl);
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const bool rtl : {false, true}) {
    if (!run_cpp(rtl)) {
      std::cerr << "C++ drawer or rail contract failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !run_lua(argv[1], rtl)) {
      std::cerr << "Lua drawer or rail contract failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
