#include "tabs_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>

namespace {

bool state(const plainroot_ui_widget* widget, uint32_t wanted) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK &&
      (info.state & wanted) != 0;
}

bool key(plainroot_ui_context* context, uint32_t key_value) {
  for (const uint32_t type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    const plainroot_ui_event_v1 event{sizeof(event), type, key_value, 0, 0, 0};
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK)
      return false;
  }
  return true;
}

bool active(const plainroot_ui_widget* tabs, uint32_t expected, const char* name) {
  uint32_t index = 0;
  return plainroot_ui_tabs_get_active_v1(tabs, &index) == PLAINROOT_UI_RESULT_OK && index == expected &&
      state(fixture::named(tabs, name, PLAINROOT_UI_WIDGET_TAB), PLAINROOT_UI_WIDGET_STATE_SELECTED);
}

bool laid_out(const plainroot_ui_widget* widget, bool visible) {
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  return plainroot_ui_widget_bounds_v1(widget, &bounds) == PLAINROOT_UI_RESULT_OK &&
      (visible ? bounds.width > 0 && bounds.height > 0 : bounds.width == 0 && bounds.height == 0);
}

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root,
              bool rtl, const std::string& action) {
  constexpr auto tabs_role = PLAINROOT_UI_WIDGET_TABS;
  constexpr auto editor_role = PLAINROOT_UI_WIDGET_TEXT_FIELD;
  using fixture::named;
  const auto* tabs = named(root, "Document tabs", tabs_role);
  if (!tabs) return false;
  const auto* field = named(tabs, "Draft", editor_role);
  if (!field) return false;
  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v5 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v5(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v5(context, &theme) != PLAINROOT_UI_RESULT_OK)
      return false;
    for (const auto& [width, height] : sizes)
      if (!fixture::layout(context, width, height) || !active(tabs, 1, "Editor") ||
          !laid_out(named(tabs, "Draft", editor_role), true) ||
          named(tabs, "Open file", PLAINROOT_UI_WIDGET_BUTTON) ||
          fixture::activate(tabs, "Open file", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, PLAINROOT_UI_WIDGET_BUTTON)) {
        std::cerr << "Unexpected initial tab, page bounds, or inactive focus at width " << width << '\n';
        return false;
      }
  }
  const auto forward = rtl ? PLAINROOT_UI_KEY_LEFT : PLAINROOT_UI_KEY_RIGHT;
  const auto back = rtl ? PLAINROOT_UI_KEY_RIGHT : PLAINROOT_UI_KEY_LEFT;
  if (!fixture::activate(root, "Document tabs", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, tabs_role) ||
      !key(context, forward) || !fixture::layout(context, 1366, 768) || !active(tabs, 2, "Output") ||
      named(tabs, "Draft", editor_role) || !laid_out(field, false) || !key(context, back) || !fixture::layout(context, 1366, 768) ||
      !key(context, PLAINROOT_UI_KEY_TAB))
    return false;
  if (!state(field, PLAINROOT_UI_WIDGET_STATE_FOCUSED) ||
      plainroot_ui_context_insert_text_v1(context, "!", 1) != PLAINROOT_UI_RESULT_OK)
    return false;
  if (!fixture::activate(tabs, "Overview", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT, PLAINROOT_UI_WIDGET_TAB) ||
      !fixture::layout(context, 1366, 768) || !active(tabs, 0, "Overview") ||
      !state(tabs, PLAINROOT_UI_WIDGET_STATE_FOCUSED) || !key(context, PLAINROOT_UI_KEY_TAB) ||
      !state(named(tabs, "Open file", PLAINROOT_UI_WIDGET_BUTTON), PLAINROOT_UI_WIDGET_STATE_FOCUSED) ||
      !key(context, PLAINROOT_UI_KEY_ENTER) || action != "open" ||
      !fixture::activate(tabs, "Editor", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT, PLAINROOT_UI_WIDGET_TAB) ||
      !fixture::layout(context, 1366, 768))
    return false;
  const char* text = nullptr;
  uint32_t size = 0;
  return active(tabs, 1, "Editor") && field == named(tabs, "Draft", editor_role) &&
      plainroot_ui_text_field_get_text_v1(field, &text, &size) == PLAINROOT_UI_RESULT_OK &&
      std::string_view(text, size).size() == 5 && std::string_view(text, size).contains('!');
}

fixture::Context make_context(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en",
              rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

bool run_cpp(bool rtl) {
  auto context = make_context(rtl);
  std::string action;
  plainroot_generated_view::Host host{};
  host.data = &action;
  host.action = [](void* data, std::string_view name) { *static_cast<std::string*>(data) = name; };
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, rtl, action);
}

#ifdef TEST_LUA_EXPORT
bool run_lua(const char* path, bool rtl) {
  auto context = make_context(rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  std::string action;
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.user_data = &action;
  options.action = [](void* data, const char* name, uint32_t size) {
    static_cast<std::string*>(data)->assign(name, size);
  };
  std::array<char, 512> error{};
  plainroot_toolkit_lua_view* view = nullptr;
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options, &view,
        error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const bool passed = exercise(context.get(), root, rtl, action);
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const bool rtl : {false, true}) {
    if (!run_cpp(rtl)) {
      std::cerr << "C++ tab fixture failed with " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !run_lua(argv[1], rtl)) {
      std::cerr << "Lua tab fixture failed with " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
