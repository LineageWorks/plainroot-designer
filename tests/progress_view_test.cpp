#include "progress_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/render/commands.hpp>
#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>

namespace {

bool near(float first, float second) { return std::abs(first - second) < 0.01F; }

std::string_view translated(std::string_view text, std::string_view context) {
  return text == "Build progress" && context == "Designer widget 1" ? "تقدم البناء" : text;
}

bool state(const plainroot_ui_widget* widget, bool busy, float value) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK &&
      info.role == PLAINROOT_UI_WIDGET_PROGRESS_INDICATOR && (info.has_value != 0) == !busy &&
      ((info.state & PLAINROOT_UI_WIDGET_STATE_BUSY) != 0) == busy && (busy || near(info.value, value));
}

uint32_t changes_for(plainroot_ui_context* context, const plainroot_ui_widget* widget) {
  uint64_t id = 0;
  if (plainroot_ui_widget_get_accessibility_id_v1(widget, &id) != PLAINROOT_UI_RESULT_OK) return 0;
  uint32_t changes = 0;
  plainroot_ui_accessibility_event_v1 event{};
  event.struct_size = sizeof(event);
  while (plainroot_ui_context_next_accessibility_event_v1(context, &event) == PLAINROOT_UI_RESULT_OK &&
         event.changes != 0)
    if (event.node_id == id) changes |= event.changes;
  return changes;
}

bool paint(plainroot_ui_context* context, const plainroot_ui_widget* linear,
           const plainroot_ui_theme_v5& theme, bool rtl, float fraction) {
  plainroot::render::CommandListV2 commands;
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  float primary[4]{};
  if (!commands.valid() ||
      plainroot_ui_theme_color_v5(&theme, PLAINROOT_UI_COLOR_PRIMARY_V3, primary) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_bounds_v1(linear, &bounds) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_context_emit_v1(context, commands.native_handle()) != PLAINROOT_UI_RESULT_OK) return false;
  bool fill = false;
  bool circle = false;
  for (std::size_t index = 0; index < commands.size(); ++index) {
    plainroot::render::CommandV2 command{};
    if (!commands.get(index, &command)) return false;
    const auto& rect = command.base;
    if (!std::equal(std::begin(primary), std::end(primary), rect.color)) continue;
    circle |= rect.type == PLAINROOT_RENDER_COMMAND_ARC;
    fill |= rect.type == PLAINROOT_RENDER_COMMAND_RECTANGLE && near(rect.y, bounds.y) &&
        near(rect.width, bounds.width * fraction) &&
        near(rect.x, rtl ? bounds.x + bounds.width - rect.width : bounds.x);
  }
  return fill && circle;
}

bool exercise(plainroot_ui_context* context, plainroot_ui_widget* root,
              plainroot_ui_widget* linear, plainroot_ui_widget* circular, bool rtl) {
  constexpr auto role = PLAINROOT_UI_WIDGET_PROGRESS_INDICATOR;
  constexpr auto value_changed = PLAINROOT_UI_ACCESSIBILITY_CHANGE_VALUE;
  constexpr auto mode_changed = value_changed | PLAINROOT_UI_ACCESSIBILITY_CHANGE_STATE;
  if (!linear || !circular ||
      fixture::named(root, rtl ? "تقدم البناء" : "Build progress", role) != linear ||
      fixture::named(root, "Refreshing", role) != circular ||
      !state(linear, false, 0.35F) || !state(circular, true, 0.0F) ||
      plainroot_ui_widget_accessibility_perform_action_v1(circular, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) !=
          PLAINROOT_UI_RESULT_INVALID_ARGUMENT) return false;
  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v5 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v5(preset, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    theme.base.base.base.base.reduced_motion = 1;
    if (plainroot_ui_context_set_theme_v5(context, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto& [width, height] : sizes) {
      uint32_t redraw = 1, active = 1;
      if (!fixture::layout(context, width, height) || !paint(context, linear, theme, rtl, 0.35F) ||
          plainroot_ui_context_advance_animations_v1(context, 0.25F, &redraw, &active) != PLAINROOT_UI_RESULT_OK ||
          redraw != 0 || active != 0) return false;
    }
  }

  (void)changes_for(context, circular);
  return plainroot_ui_progress_indicator_set_value_v1(circular, 0.75F) == PLAINROOT_UI_RESULT_OK &&
      state(circular, false, 0.75F) && changes_for(context, circular) == mode_changed &&
      plainroot_ui_progress_indicator_set_value_v1(circular, 0.8F) == PLAINROOT_UI_RESULT_OK &&
      state(circular, false, 0.8F) && changes_for(context, circular) == value_changed &&
      plainroot_ui_progress_indicator_set_value_v1(circular, std::numeric_limits<float>::infinity()) ==
          PLAINROOT_UI_RESULT_INVALID_ARGUMENT &&
      plainroot_ui_progress_indicator_set_value_v1(circular, 1.01F) == PLAINROOT_UI_RESULT_INVALID_ARGUMENT &&
      plainroot_ui_progress_indicator_set_value_v1(circular, 0.8F) == PLAINROOT_UI_RESULT_OK &&
      state(circular, false, 0.8F) && changes_for(context, circular) == 0 &&
      plainroot_ui_progress_indicator_set_indeterminate_v1(circular, 1) == PLAINROOT_UI_RESULT_OK &&
      state(circular, true, 0.0F) && changes_for(context, circular) == mode_changed;
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en",
      rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR), plainroot_ui_context_destroy};
}

bool run_cpp(bool rtl) {
  auto context = context_for(rtl);
  plainroot_generated_view::Host host{};
  if (rtl) host.translate = [](void*, std::string_view text, std::string_view key) { return translated(text, key); };
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  using plainroot_generated_view::progress_indicator;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      progress_indicator(host, "unknown") == nullptr && exercise(context.get(), root,
          progress_indicator(host, "build"), progress_indicator(host, "refresh"), rtl);
}

#ifdef TEST_LUA_EXPORT
bool run_lua(const char* path, bool rtl) {
  auto context = context_for(rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  if (rtl) options.translate = [](void*, const char* text, uint32_t size, const char* key, uint32_t key_size, uint32_t* length) {
    const auto message = translated({text, size}, key ? std::string_view(key, key_size) : std::string_view{});
    *length = static_cast<uint32_t>(message.size());
    return message.data();
  };
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options, &view,
        error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const auto get = [view](std::string_view id) {
    return plainroot_toolkit_lua_view_get_progress_indicator_v1(view, id.data(), static_cast<uint32_t>(id.size()));
  };
  const auto* original = get("refresh");
  uint64_t original_id = 0, reloaded_id = 0;
  const bool passed = get("unknown") == nullptr &&
      plainroot_ui_widget_get_accessibility_id_v1(original, &original_id) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, get("build"), get("refresh"), rtl) &&
      plainroot_toolkit_lua_view_reload_v1(view, error.data(), error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
      plainroot_ui_widget_get_accessibility_id_v1(get("refresh"), &reloaded_id) == PLAINROOT_UI_RESULT_OK &&
      reloaded_id != original_id && state(get("refresh"), true, 0.0F) && state(get("build"), false, 0.35F);
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const bool rtl : {false, true}) {
    if (!run_cpp(rtl)) {
      std::cerr << "C++ progress fixture failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !run_lua(argv[1], rtl)) {
      std::cerr << "Lua progress fixture failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
