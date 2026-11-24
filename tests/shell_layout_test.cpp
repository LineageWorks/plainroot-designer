#include "shell_layout_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>

namespace {
using fixture::named;

const plainroot_ui_widget* child(const plainroot_ui_widget* widget, std::size_t index) {
  const plainroot_ui_widget* result = nullptr;
  (void)plainroot_ui_widget_accessibility_child_at_v1(widget, index, &result);
  return result;
}

plainroot_ui_rect_v1 bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 result{};
  result.struct_size = sizeof(result);
  (void)plainroot_ui_widget_bounds_v1(widget, &result);
  return result;
}

bool near(float first, float second) { return std::abs(first - second) < 0.1F; }

bool focused(const plainroot_ui_widget* widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK &&
      (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED);
}

bool key(plainroot_ui_context* context, uint32_t value) {
  for (const uint32_t type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    const plainroot_ui_event_v1 event{sizeof(event), type, value, 0, 0, 0};
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK) return false;
  }
  return true;
}

bool toolbar_geometry(const plainroot_ui_widget* toolbar, int width, bool rtl) {
  const auto region = bounds(toolbar);
  const auto start = bounds(child(toolbar, 0));
  const auto end = bounds(child(toolbar, 2));
  const float inset = rtl ? end.x - region.x : region.x + region.width - end.x - end.width;
  return start.width > 0 && end.width > 0 && near(inset, 8) &&
      (width == 390 ? end.y > start.y : near(end.y, start.y));
}

bool split_geometry(const plainroot_ui_widget* pane, bool horizontal, bool rtl, float ratio,
                    float minimum, float divider) {
  const auto region = bounds(pane);
  const auto first = bounds(child(pane, 0));
  const auto second = bounds(child(pane, 1));
  const float available = (horizontal ? region.width : region.height) - divider;
  const float share = horizontal ? first.width : first.height;
  const float other = horizontal ? second.width : second.height;
  if (available < 2 * minimum) return false;
  const float position = horizontal ? (rtl ? first.x - second.x : second.x - first.x)
                                    : second.y - first.y;
  return near(share, std::clamp(available * ratio, minimum, available - minimum)) &&
      near(share + other, available) && near(position, (horizontal && rtl ? other : share) + divider);
}

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root,
              const std::string& action, bool rtl) {
  constexpr auto split_role = PLAINROOT_UI_WIDGET_SPLIT_PANE;
  const auto* toolbar = named(root, "Project commands", PLAINROOT_UI_WIDGET_TOOLBAR);
  const auto* horizontal = named(root, "Project split", split_role);
  const auto* vertical = named(root, "Output split", split_role);
  const auto* incomplete = named(root, "Unfinished split", split_role);
  if (!toolbar || !horizontal || !vertical || !incomplete || !child(incomplete, 1) || child(incomplete, 2))
    return false;
  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v5 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v5(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v5(context, &theme) != PLAINROOT_UI_RESULT_OK)
      return false;
    for (const auto& [width, height] : sizes)
      if (!fixture::layout(context, width, height) || !toolbar_geometry(toolbar, width, rtl) ||
          !split_geometry(horizontal, true, rtl, 0.40F, 160, 10) ||
          !split_geometry(vertical, false, rtl, 0.60F, 30, 12)) {
        std::cerr << "Toolbar or split pane geometry failed at width " << width << ", theme " << preset << '\n';
        return false;
      }
  }

  if (!fixture::activate(toolbar, "Run selected project", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS))
    return false;
  for (const auto* title : {"Check selected project", "Preview", "Generated code"})
    if (!key(context, PLAINROOT_UI_KEY_TAB) || !focused(named(toolbar, title))) return false;
  if (!key(context, PLAINROOT_UI_KEY_ENTER) || action != "code") return false;

  return fixture::activate(root, "Project split", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, split_role) &&
      key(context, rtl ? PLAINROOT_UI_KEY_LEFT : PLAINROOT_UI_KEY_RIGHT) &&
      fixture::activate(root, "Output split", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, split_role) &&
      key(context, PLAINROOT_UI_KEY_DOWN) && fixture::layout(context, 1366, 768) &&
      split_geometry(horizontal, true, rtl, 0.42F, 160, 10) &&
      split_geometry(vertical, false, rtl, 0.62F, 30, 12);
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en",
              rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

bool run_cpp(bool rtl) {
  auto context = context_for(rtl);
  std::string action;
  plainroot_generated_view::Host host{};
  host.data = &action;
  host.action = [](void* data, std::string_view name) { *static_cast<std::string*>(data) = name; };
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, action, rtl);
}

#ifdef TEST_LUA_EXPORT
bool run_lua(const char* path, bool rtl) {
  auto context = context_for(rtl);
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
  const bool passed = exercise(context.get(), plainroot_toolkit_lua_view_get_root_v1(view), action, rtl);
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const bool rtl : {false, true}) {
    if (!run_cpp(rtl)) {
      std::cerr << "C++ shell controls failed with " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !run_lua(argv[1], rtl)) {
      std::cerr << "Lua shell controls failed with " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
