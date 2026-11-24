#include "list_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>
#include <string>

namespace {

struct Events {
  std::string action;
  std::string binding;
  unsigned changes = 0;
  bool checked = false;

  void change(std::string_view name, bool value) {
    binding = name;
    checked = value;
    ++changes;
  }
};

plainroot_ui_rect_v1 bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 result{};
  result.struct_size = sizeof(result);
  (void)plainroot_ui_widget_bounds_v1(widget, &result);
  return result;
}

bool state(const plainroot_ui_widget* widget, uint32_t flag) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK &&
      (info.state & flag);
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

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root, const Events& events, bool rtl) {
  const auto* list = fixture::named(root, "Folders", PLAINROOT_UI_WIDGET_LIST);
  const auto* inbox = fixture::named(list, "Inbox row", PLAINROOT_UI_WIDGET_LIST_ITEM);
  const auto* archive = fixture::named(list, "Archive row", PLAINROOT_UI_WIDGET_LIST_ITEM);
  const auto* labels = fixture::named(list, "Labels row", PLAINROOT_UI_WIDGET_LIST_ITEM);
  const auto* title = fixture::named(inbox, "Inbox", PLAINROOT_UI_WIDGET_LABEL);
  const auto* pin = fixture::named(inbox, "Pin inbox", PLAINROOT_UI_WIDGET_CHECKBOX);
  const auto* open = fixture::named(archive, "Open", PLAINROOT_UI_WIDGET_BUTTON);
  const auto* labels_title = fixture::named(labels, "Labels", PLAINROOT_UI_WIDGET_LABEL);
  if (!title || !pin || !open || !labels_title) return false;
  size_t children = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(list, &children) != PLAINROOT_UI_RESULT_OK || children != 3)
    return false;

  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v1(context, &theme) != PLAINROOT_UI_RESULT_OK)
      return false;
    for (const auto& [width, height] : {std::pair{390, 844}, {768, 1024}, {1366, 768}}) {
      if (!fixture::layout(context, width, height)) return false;
      const auto first = bounds(inbox);
      const auto second = bounds(archive);
      const auto third = bounds(labels);
      const auto head = bounds(title);
      const auto check = bounds(pin);
      const auto top_aligned = bounds(labels_title);
      if (first.height < 56 || second.height < 72 || third.height < 88 ||
          second.y < first.y + first.height || third.y < second.y + second.height ||
          ((head.x > check.x) != rtl) || check.width <= 0 || head.width <= 0 ||
          top_aligned.y < third.y || top_aligned.y > third.y + 12)
        return false;
    }
  }
  constexpr auto focused = PLAINROOT_UI_WIDGET_STATE_FOCUSED;
  constexpr auto checked = PLAINROOT_UI_WIDGET_STATE_CHECKED;
  return !state(pin, checked) && key(context, PLAINROOT_UI_KEY_TAB) && state(pin, focused) &&
      key(context, PLAINROOT_UI_KEY_SPACE) && state(pin, checked) &&
      key(context, PLAINROOT_UI_KEY_TAB) && state(open, focused) &&
      key(context, PLAINROOT_UI_KEY_ENTER) && events.action == "archive.open" &&
      events.changes == 1 && events.checked && events.binding == "value_4" &&
      fixture::layout(context, 390, 844) && state(open, focused) && state(pin, checked);
}

fixture::Context context_for(const char* language, bool rtl) {
  return {plainroot::designer::create_context(language, rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

bool run_cpp(const char* language, bool rtl) {
  auto context = context_for(language, rtl);
  Events events;
  plainroot_generated_view::Host host{};
  host.data = &events;
  host.action = [](void* data, std::string_view name) { static_cast<Events*>(data)->action = name; };
  host.toggle_changed = [](void* data, std::string_view name, bool value) {
    static_cast<Events*>(data)->change(name, value);
  };
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, events, rtl);
}

#ifdef TEST_LUA_EXPORT
bool run_lua(const char* path, const char* language, bool rtl) {
  auto context = context_for(language, rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  Events events;
  plainroot_toolkit_lua_action_definition_v1 definition{};
  definition.struct_size = sizeof(definition);
  definition.action_id_utf8 = "archive.open";
  definition.action_id_length = std::string_view(definition.action_id_utf8).size();
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.user_data = &events;
  options.action_definitions = &definition;
  options.action_definition_count = 1;
  options.action_event = [](void* data, const plainroot_toolkit_lua_action_event_v1* event) {
    static_cast<Events*>(data)->action.assign(event->action_id_utf8, event->action_id_length);
  };
  std::array<char, 512> error{};
  plainroot_toolkit_lua_view* view = nullptr;
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options, &view,
        error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const auto changed = [](void* data, const char* name, uint32_t size, uint32_t value) {
    static_cast<Events*>(data)->change({name, size}, value != 0);
  };
  const bool passed = plainroot_toolkit_lua_view_set_boolean_changed_v1(view, changed, &events, nullptr, 0) ==
      PLAINROOT_TOOLKIT_LUA_RESULT_OK && exercise(context.get(), root, events, rtl);
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const auto& [language, rtl] : {std::pair{"en", false}, {"de", false}, {"ru", false},
                                      {"ar", true}, {"he", true}}) {
    if (!run_cpp(language, rtl)) {
      std::cerr << "C++ list layout or item interaction differs for " << language << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !run_lua(argv[1], language, rtl)) {
      std::cerr << "Lua list layout or item interaction differs for " << language << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
