#include "composition_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/render/commands.hpp>
#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <cmath>
#include <iostream>

namespace {

struct Actions {
  std::string name;
  int count = 0;

  void dispatch(std::string_view action) {
    name = action;
    ++count;
  }
};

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

bool nearly(float left, float right) { return std::abs(left - right) < 0.1F; }

bool focused(const plainroot_ui_widget* widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK &&
      (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED);
}

bool check_alignment(const plainroot_ui_widget* root, bool rtl) {
  constexpr std::array positions{1.0F, 0.5F, 0.0F};
  for (std::size_t index = 0; index < positions.size(); ++index) {
    const auto* alignment = child(root, 3 + index);
    const auto box = bounds(alignment);
    const auto leaf = bounds(child(alignment, 0));
    const float inline_position = rtl ? 1.0F - positions[index] : positions[index];
    if (leaf.width <= 0 || leaf.height <= 0 || box.width <= leaf.width || box.height <= leaf.height ||
        !nearly(leaf.x - box.x, (box.width - leaf.width) * inline_position) ||
        !nearly(leaf.y - box.y, (box.height - leaf.height) * positions[index]))
      return false;
  }
  const auto* alignment = child(root, 6);
  const auto box = bounds(alignment);
  const auto leaf = bounds(child(alignment, 0));
  return leaf.width > 0 && leaf.height > 0 && nearly(leaf.x, box.x) &&
      nearly(leaf.y, box.y) && nearly(leaf.width, box.width) && nearly(leaf.height, box.height);
}

bool check_positions(const plainroot_ui_widget* root, int width, bool rtl) {
  const auto* centered = child(root, 0);
  const auto start = bounds(child(centered, 0));
  const auto mid = bounds(child(centered, 1));
  const auto end = bounds(child(centered, 2));
  if (!(start.width > 0 && mid.width > 0 && end.width > 0) ||
      !nearly(start.x, rtl ? width - start.width : 0) ||
      !nearly(end.x, rtl ? 0 : width - end.width) ||
      !nearly(mid.x + mid.width * 0.5F, width * 0.5F))
    return false;

  const auto* adaptive = child(root, 1);
  const auto* first_action = child(adaptive, 0);
  const auto first = bounds(first_action);
  const auto second = bounds(child(adaptive, 1));
  const auto inline_gap = rtl ? first.x - second.x - second.width : second.x - first.x - first.width;
  return focused(first_action) && (width < 600
      ? nearly(first.y, second.y) && nearly(inline_gap, 14)
      : nearly(first.x, second.x) && nearly(second.y - first.y - first.height, 14));
}

bool check_overlay(plainroot_ui_context* context, const plainroot_ui_widget* root, const Actions& actions) {
  const auto* scroll = child(root, 2);
  const auto* overlay = child(scroll, 0);
  const auto viewport = bounds(scroll);
  const auto back = bounds(child(overlay, 0));
  const auto front = bounds(child(overlay, 1));
  if (back.width <= 0 || back.height <= viewport.height || !nearly(back.x, front.x) ||
      !nearly(back.y, front.y) || !nearly(back.width, front.width) || !nearly(back.height, front.height) ||
      !fixture::activate(overlay, "Back action", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)) {
    std::cerr << "Expected overlapping actions inside the scroll viewport\n";
    return false;
  }

  for (const uint32_t type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    const plainroot_ui_event_v1 tab{sizeof(tab), type, PLAINROOT_UI_KEY_TAB, 0, 0, 0};
    if (plainroot_ui_context_handle_event_v1(context, &tab) != PLAINROOT_UI_RESULT_OK)
      return false;
  }
  if (!focused(child(overlay, 1)) || !fixture::layout(context, 600, 768)) {
    std::cerr << "Tab did not move focus to the front action\n";
    return false;
  }

  plainroot::render::CommandListV2 commands;
  if (!commands.valid() ||
      plainroot_ui_context_emit_v1(context, commands.native_handle()) != PLAINROOT_UI_RESULT_OK)
    return false;
  bool clipped = false;
  for (std::size_t index = 0; index < commands.size(); ++index) {
    plainroot::render::CommandV2 command{};
    if (!commands.get(index, &command)) return false;
    const auto& base = command.base;
    if (base.has_clip && base.clip_height > 0 && base.clip_y >= viewport.y &&
        base.clip_y + base.clip_height <= viewport.y + viewport.height)
      clipped = true;
  }
  const auto click = [&](float y) {
    for (const uint32_t type : {PLAINROOT_UI_EVENT_POINTER_DOWN, PLAINROOT_UI_EVENT_POINTER_UP}) {
      const plainroot_ui_event_v1 event{sizeof(event), type, 0, 0, front.x + front.width * 0.5F, y};
      if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK)
        return false;
    }
    return true;
  };
  const bool passed = clipped && click(viewport.y + viewport.height + 2) && actions.count == 0 &&
      click(viewport.y + viewport.height * 0.5F) && actions.count == 1 && actions.name == "front";
  if (!passed)
    std::cerr << "Expected a clipped overlay and one pointer activation of its front action\n";
  return passed;
}

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root,
              const Actions& actions, bool rtl) {
  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768},
                             std::pair{599, 768}, std::pair{600, 768}};
  if (!fixture::layout(context, 390, 844) ||
      !fixture::activate(root, "First action", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)) {
    std::cerr << "The compact view must lay out and focus its first action\n";
    return false;
  }
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v5 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v5(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v5(context, &theme) != PLAINROOT_UI_RESULT_OK)
      return false;
    for (const auto& [width, height] : sizes) {
      if (!fixture::layout(context, width, height) ||
          !check_positions(root, width, rtl) || !check_alignment(root, rtl)) {
        std::cerr << "Layout composition failed at width " << width << " with theme " << preset << '\n';
        return false;
      }
    }
  }
  return check_overlay(context, root, actions);
}

fixture::Context make_context(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en",
              rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

bool run_cpp(bool rtl) {
  auto context = make_context(rtl);
  Actions actions;
  plainroot_generated_view::Host host{};
  host.data = &actions;
  host.action = [](void* data, std::string_view action) {
    static_cast<Actions*>(data)->dispatch(action);
  };
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) {
    std::cerr << "Could not attach the C++ view\n";
    return false;
  }
  return exercise(context.get(), root, actions, rtl);
}

#ifdef TEST_LUA_EXPORT
bool run_lua(const char* path, bool rtl) {
  auto context = make_context(rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  Actions actions;
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.user_data = &actions;
  options.action = [](void* data, const char* action, uint32_t size) {
    static_cast<Actions*>(data)->dispatch({action, size});
  };
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options, &view,
        error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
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
      std::cerr << "C++ composition failed with " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !run_lua(argv[1], rtl)) {
      std::cerr << "Lua composition failed with " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
