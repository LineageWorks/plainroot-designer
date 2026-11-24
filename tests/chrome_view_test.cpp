#include "chrome_view.hpp"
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

using Events = std::vector<std::string>;

bool check(bool passed, std::string_view message) {
  if (!passed) std::cerr << message << '\n';
  return passed;
}

bool state(const plainroot_ui_widget* widget, std::uint32_t flag) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK && (info.state & flag) != 0;
}

bool focus(const plainroot_ui_widget* widget) {
  return plainroot_ui_widget_accessibility_perform_action_v1(
      const_cast<plainroot_ui_widget*>(widget), PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) == PLAINROOT_UI_RESULT_OK;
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

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root, Events& events, bool rtl) {
  constexpr auto expanded = PLAINROOT_UI_WIDGET_STATE_EXPANDED;
  constexpr auto focused = PLAINROOT_UI_WIDGET_STATE_FOCUSED;
  constexpr auto disabled = PLAINROOT_UI_WIDGET_STATE_DISABLED;
  const auto* back = fixture::named(root, "Back");
  const auto* save = fixture::named(root, "Save");
  const auto* more = fixture::named(root, "More actions");
  const auto* file = fixture::named(root, "File actions");
  const auto* empty = fixture::named(root, "Empty menu");
  const auto* title = fixture::named(root, "Workspace", PLAINROOT_UI_WIDGET_LABEL);
  if (!check(back && save && more && file && empty && title && state(empty, disabled) && events.empty(),
             "mount named app bar and menus without dispatch and disable the empty trigger")) return false;
  const auto send = [&](std::uint32_t value) { return key(context, value); };
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v1(context, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto& [width, height] : {std::pair{390, 844}, {768, 1024}, {1366, 768}}) {
      events.clear();
      if (!fixture::layout(context, width, height)) return false;
      const auto leading = bounds(back);
      const auto caption = bounds(title);
      const auto trailing = bounds(more);
      if (!check(leading.width > 0 && caption.width > 0 && trailing.width > 0 &&
                 (rtl ? leading.x > caption.x && caption.x > trailing.x
                      : leading.x < caption.x && caption.x < trailing.x), "mirror the app bar slots")) return false;
      if (!check(focus(back) && send(PLAINROOT_UI_KEY_ENTER) && focus(save) && send(PLAINROOT_UI_KEY_ENTER) &&
                 events == Events{"route.back", "project.save"}, "dispatch both app bar commands")) return false;
      if (!check(focus(more) && send(PLAINROOT_UI_KEY_ENTER) && state(more, expanded) &&
                 send(rtl ? PLAINROOT_UI_KEY_LEFT : PLAINROOT_UI_KEY_RIGHT) && send(PLAINROOT_UI_KEY_ESCAPE) &&
                 state(more, expanded) && send(PLAINROOT_UI_KEY_ENTER) && send(PLAINROOT_UI_KEY_DOWN) &&
                 send(PLAINROOT_UI_KEY_ENTER) && state(more, focused) && !state(more, expanded) &&
                 events == Events{"route.back", "project.save", "export.lua"},
                 "skip inactive entries, dismiss a submenu, dispatch its command, and return to the trigger")) return false;
    }
  }
  return check(focus(file) && send(PLAINROOT_UI_KEY_ENTER) && state(file, expanded) &&
               send(PLAINROOT_UI_KEY_ESCAPE) && state(file, focused) &&
               send(PLAINROOT_UI_KEY_ENTER) && send(PLAINROOT_UI_KEY_ENTER) &&
               state(file, focused) && events.back() == "project.open", "activate and dismiss a standalone menu");
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en", rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

plainroot_ui_widget* install_parent(plainroot_ui_context* context) {
  auto* parent = plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  return parent && plainroot_ui_context_set_root_v1(context, parent) == PLAINROOT_UI_RESULT_OK ? parent : nullptr;
}

bool open_file(plainroot_ui_context* context, const plainroot_ui_widget* root) {
  const auto* file = fixture::named(root, "File actions");
  return fixture::layout(context, 390, 844) && focus(file) && key(context, PLAINROOT_UI_KEY_ENTER) &&
      state(file, PLAINROOT_UI_WIDGET_STATE_EXPANDED);
}

bool run_cpp(bool rtl) {
  Events events;
  plainroot_generated_view::Host host{};
  host.data = &events;
  host.action = [](void* data, std::string_view name) { static_cast<Events*>(data)->emplace_back(name); };
  const auto context = context_for(rtl);
  auto* parent = context ? install_parent(context.get()) : nullptr;
  auto* root = parent ? plainroot_generated_view::create(context.get(), host) : nullptr;
  if (!root || plainroot_ui_widget_add_child_v1(parent, root) != PLAINROOT_UI_RESULT_OK ||
      !exercise(context.get(), root, events, rtl) || !open_file(context.get(), root) ||
      plainroot_ui_widget_destroy_subtree_v1(root) != PLAINROOT_UI_RESULT_OK) return false;
  auto* replacement = plainroot_generated_view::create(context.get(), host);
  return replacement && plainroot_ui_widget_add_child_v1(parent, replacement) == PLAINROOT_UI_RESULT_OK &&
      open_file(context.get(), replacement);
}

#ifdef TEST_LUA_EXPORT
bool run_lua(const char* path, bool rtl) {
  Events events;
  const auto context = context_for(rtl);
  auto* parent = context ? install_parent(context.get()) : nullptr;
  const auto definition = [](std::string_view id) {
    return plainroot_toolkit_lua_action_definition_v1{sizeof(plainroot_toolkit_lua_action_definition_v1),
        id.data(), static_cast<std::uint32_t>(id.size()), nullptr, 0};
  };
  const std::array definitions{definition("route.back"), definition("project.save"), definition("unused"),
      definition("export.cpp"), definition("export.lua"), definition("project.open")};
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.user_data = &events;
  options.action_event = [](void* data, const plainroot_toolkit_lua_action_event_v1* event) {
    static_cast<Events*>(data)->emplace_back(event->action_id_utf8, event->action_id_length);
  };
  options.action_definitions = definitions.data();
  options.action_definition_count = definitions.size();
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (!parent || plainroot_toolkit_lua_view_create_v1(context.get(), parent, path, &options, &view, error.data(), error.size())
          != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const auto root = [&] { return plainroot_toolkit_lua_view_get_root_v1(view); };
  const bool passed = exercise(context.get(), root(), events, rtl) && open_file(context.get(), root()) &&
      plainroot_toolkit_lua_view_reload_v1(view, error.data(), error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
      open_file(context.get(), root());
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const bool rtl : {false, true}) {
    if (!check(run_cpp(rtl), "C++ app bar and menus")) return 1;
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !check(run_lua(argv[1], rtl), "Lua app bar and menus")) return 1;
#else
    (void)argc;
    (void)argv;
#endif
  }
}
