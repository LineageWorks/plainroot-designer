#include "date_time_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/render/commands.hpp>
#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>
#include <memory>

namespace {

bool time_is(const plainroot_ui_widget* picker, uint32_t hour, uint32_t minute) {
  plainroot_core_time_of_day_v1 time{sizeof(time), 0, 0, 0, 0};
  return plainroot_ui_time_picker_get_time_v1(picker, &time) == PLAINROOT_UI_RESULT_OK &&
      time.hour == hour && time.minute == minute && time.second == 0 && time.nanoseconds == 0;
}

bool date_is(const plainroot_ui_widget* picker, uint32_t month, uint32_t day) {
  plainroot_core_civil_date_v1 date{sizeof(date), 0, 0, 0};
  uint32_t selected = 0;
  return plainroot_ui_date_picker_get_date_v1(picker, &date, &selected) == PLAINROOT_UI_RESULT_OK &&
      selected && date.year == 2024 && date.month == month && date.day == day;
}

bool key(plainroot_ui_context* context, uint32_t symbol) {
  const plainroot_ui_event_v1 event{sizeof(event), PLAINROOT_UI_EVENT_KEY_DOWN, symbol, 0, 0, 0};
  uint8_t handled = 0;
  return plainroot_ui_context_handle_event_v2(context, &event, &handled) == PLAINROOT_UI_RESULT_OK && handled;
}

bool render_presets(plainroot_ui_context* context) {
  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  std::unique_ptr<plainroot_render_command_list_v2, decltype(&plainroot_render_command_list_v2_destroy)>
      commands(plainroot_render_command_list_v2_create(), plainroot_render_command_list_v2_destroy);
  if (!commands) return false;
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v1(context, &theme) != PLAINROOT_UI_RESULT_OK)
      return false;
    for (const auto& [width, height] : sizes) {
      plainroot_render_command_list_v2_clear(commands.get());
      if (!fixture::layout(context, width, height) ||
          plainroot_ui_context_emit_v1(context, commands.get()) != PLAINROOT_UI_RESULT_OK ||
          plainroot_render_command_list_v2_count(commands.get()) == 0)
        return false;
    }
  }
  return true;
}

bool exercise(plainroot_ui_context* context, plainroot_ui_widget* date,
              plainroot_ui_widget* departure, plainroot_ui_widget* returning, bool rtl) {
  uint32_t calendar = 0;
  uint32_t mode = 0;
  const plainroot_core_civil_date_v1 invalid_date{sizeof(invalid_date), 2024, 3, 2};
  const plainroot_core_time_of_day_v1 invalid_time{sizeof(invalid_time), 14, 16, 0, 0};
  if (!date_is(date, 2, 29) ||
      plainroot_ui_date_picker_get_calendar_system_v1(date, &calendar) != PLAINROOT_UI_RESULT_OK ||
      calendar != PLAINROOT_UI_CALENDAR_HEBREW ||
      plainroot_ui_date_picker_set_date_v1(date, &invalid_date) != PLAINROOT_UI_RESULT_INVALID_ARGUMENT ||
      !time_is(departure, 13, 45) ||
      plainroot_ui_time_picker_get_mode_v1(departure, &mode) != PLAINROOT_UI_RESULT_OK ||
      mode != PLAINROOT_UI_TIME_PICKER_INPUT ||
      plainroot_ui_time_picker_set_time_v1(departure, &invalid_time) != PLAINROOT_UI_RESULT_INVALID_ARGUMENT ||
      !time_is(returning, 23, 59) ||
      plainroot_ui_time_picker_get_mode_v1(returning, &mode) != PLAINROOT_UI_RESULT_OK ||
      mode != PLAINROOT_UI_TIME_PICKER_DIAL ||
      !render_presets(context)) {
    std::cerr << "Picker properties or rendering failed\n";
    return false;
  }

  unsigned date_changes = 0;
  unsigned time_changes = 0;
  const auto changed = [](void* data, plainroot_ui_widget*) { ++*static_cast<unsigned*>(data); };
  const auto focus = [](plainroot_ui_widget* widget) {
    return plainroot_ui_widget_accessibility_perform_action_v1(
        widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) == PLAINROOT_UI_RESULT_OK;
  };
  const bool passed =
      plainroot_ui_date_time_picker_set_changed_v1(date, changed, &date_changes) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_date_time_picker_set_changed_v1(departure, changed, &time_changes) == PLAINROOT_UI_RESULT_OK &&
      focus(date) && key(context, rtl ? PLAINROOT_UI_KEY_LEFT : PLAINROOT_UI_KEY_RIGHT) &&
      key(context, PLAINROOT_UI_KEY_ENTER) && date_is(date, 3, 1) && date_changes == 1 &&
      key(context, rtl ? PLAINROOT_UI_KEY_LEFT : PLAINROOT_UI_KEY_RIGHT) &&
      key(context, PLAINROOT_UI_KEY_ENTER) && date_is(date, 3, 1) && date_changes == 1 &&
      focus(departure) && key(context, PLAINROOT_UI_KEY_UP) && time_is(departure, 14, 15) &&
      key(context, rtl ? PLAINROOT_UI_KEY_LEFT : PLAINROOT_UI_KEY_RIGHT) &&
      key(context, PLAINROOT_UI_KEY_CHARACTER_BASE_V1 + '1') &&
      key(context, PLAINROOT_UI_KEY_CHARACTER_BASE_V1 + '6') && time_is(departure, 14, 15) && time_changes == 1 &&
      key(context, PLAINROOT_UI_KEY_ENTER) &&
      plainroot_ui_time_picker_get_mode_v1(departure, &mode) == PLAINROOT_UI_RESULT_OK &&
      mode == PLAINROOT_UI_TIME_PICKER_DIAL;
  (void)plainroot_ui_date_time_picker_set_changed_v1(date, nullptr, nullptr);
  (void)plainroot_ui_date_time_picker_set_changed_v1(departure, nullptr, nullptr);
  return passed;
}

fixture::Context context_for(const char* language, bool rtl) {
  return {plainroot::designer::create_context(language, rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

bool test_cpp(const char* language, bool rtl) {
  auto context = context_for(language, rtl);
  plainroot_generated_view::Host host{};
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  const auto get = [&](std::string_view binding) { return plainroot_generated_view::date_time_picker(host, binding); };
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      !get("unknown") && exercise(context.get(), get("travel_day"), get("departure"), get("return_time"), rtl);
}

#ifdef TEST_LUA_EXPORT
bool test_lua(const char* path, const char* language, bool rtl) {
  auto context = context_for(language, rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, nullptr, &view, error.data(), error.size()) !=
      PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const auto get = [&](std::string_view binding) {
    return plainroot_toolkit_lua_view_get_date_time_picker_v1(view, binding.data(), binding.size());
  };
  const bool passed = !get("unknown") && exercise(context.get(), get("travel_day"), get("departure"),
      get("return_time"), rtl) &&
      plainroot_toolkit_lua_view_reload_v1(view, error.data(), error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
      date_is(get("travel_day"), 2, 29) && time_is(get("departure"), 13, 45);
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const auto& [language, rtl] : {std::pair{"en", false}, {"de", false}, {"ru", false},
                                      {"ar", true}, {"he", true}}) {
    if (!test_cpp(language, rtl)) {
      std::cerr << "C++ date and time picker parity failed for " << language << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !test_lua(argv[1], language, rtl)) {
      std::cerr << "Lua date and time picker parity failed for " << language << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
