#include "disclosure_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/ui/content.h>
#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>

namespace {

struct Action {
  unsigned count = 0;
  bool valid = true;

  void dispatch(std::string_view command) {
    ++count;
    valid = valid && command == "draft.reset";
  }
};

bool state(const plainroot_ui_widget* widget, uint32_t flag) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK &&
      (info.state & flag) != 0;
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

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root, Action& action, bool rtl) {
  constexpr auto disclosure = PLAINROOT_UI_WIDGET_DISCLOSURE;
  constexpr auto expanded = PLAINROOT_UI_WIDGET_STATE_EXPANDED;
  constexpr auto focused = PLAINROOT_UI_WIDGET_STATE_FOCUSED;
  constexpr auto focus = PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS;
  using fixture::named;
  auto* advanced = const_cast<plainroot_ui_widget*>(named(root, "Advanced", disclosure));
  const auto* more = named(root, "More options", disclosure);
  const auto* reset = named(advanced, "Reset", PLAINROOT_UI_WIDGET_BUTTON);
  if (!advanced || !more || !reset || state(advanced, expanded) || !state(more, expanded) ||
      named(advanced, "Draft") || !named(more, "Visible by default")) return false;

  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v1(context, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto& [width, height] : sizes) {
      if (!fixture::layout(context, width, height)) return false;
      const auto header = bounds(reset);
      const auto group = bounds(advanced);
      const auto midpoint = group.x + group.width / 2;
      if (header.width <= 0 || header.height <= 0 || (header.x + header.width / 2 < midpoint) != rtl)
        return false;
    }
  }

  if (!fixture::activate(root, "Advanced", focus, disclosure) || !key(context, PLAINROOT_UI_KEY_TAB) ||
      !state(reset, focused) || !key(context, PLAINROOT_UI_KEY_ENTER) || action.count != 1 ||
      !action.valid || state(advanced, expanded)) return false;
  if (!fixture::activate(root, "Advanced", focus, disclosure) || !key(context, PLAINROOT_UI_KEY_SPACE) ||
      !state(advanced, expanded) || !fixture::layout(context, 1366, 768)) return false;

  auto* draft = const_cast<plainroot_ui_widget*>(named(advanced, "Draft", PLAINROOT_UI_WIDGET_TEXT_FIELD));
  if (!draft || !fixture::activate(advanced, "Draft", focus, PLAINROOT_UI_WIDGET_TEXT_FIELD) ||
      plainroot_ui_context_insert_text_v1(context, "!", 1) != PLAINROOT_UI_RESULT_OK ||
      !fixture::layout(context, 390, 844) || !state(draft, focused) ||
      plainroot_ui_disclosure_set_expanded_v1(advanced, 0) != PLAINROOT_UI_RESULT_OK ||
      !state(advanced, focused) || state(draft, focused) || named(advanced, "Draft") ||
      plainroot_ui_widget_accessibility_perform_action_v1(draft, focus) == PLAINROOT_UI_RESULT_OK)
    return false;

  if (!key(context, PLAINROOT_UI_KEY_ENTER) || !state(advanced, expanded) ||
      !fixture::layout(context, 768, 1024) ||
      named(advanced, "Draft", PLAINROOT_UI_WIDGET_TEXT_FIELD) != draft) return false;
  const char* text = nullptr;
  uint32_t size = 0;
  return plainroot_ui_text_field_get_text_v1(draft, &text, &size) == PLAINROOT_UI_RESULT_OK &&
      size == 5 && std::string_view(text, size).contains('!');
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en",
              rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR), plainroot_ui_context_destroy};
}

bool run_cpp(bool rtl) {
  auto context = context_for(rtl);
  Action action;
  plainroot_generated_view::Host host{};
  host.data = &action;
  host.action = [](void* data, std::string_view command) { static_cast<Action*>(data)->dispatch(command); };
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, action, rtl);
}

#ifdef TEST_LUA_EXPORT
bool run_lua(const char* path, bool rtl) {
  auto context = context_for(rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  Action action;
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.user_data = &action;
  options.action = [](void* data, const char* command, uint32_t size) {
    static_cast<Action*>(data)->dispatch({command, size});
  };
  std::array<char, 512> error{};
  plainroot_toolkit_lua_view* view = nullptr;
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options, &view,
        error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const bool passed = exercise(context.get(), root, action, rtl);
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const bool rtl : {false, true}) {
    if (!run_cpp(rtl)) {
      std::cerr << "C++ disclosure fixture failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !run_lua(argv[1], rtl)) {
      std::cerr << "Lua disclosure fixture failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
