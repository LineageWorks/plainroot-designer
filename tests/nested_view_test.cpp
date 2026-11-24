#include "nested_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <cmath>
#include <iostream>

namespace {

using fixture::named;

struct BindingEvents {
  std::string id;
  double value = 0;
  int count = 0;
  std::string action;
  int activations = 0;

  void changed(std::string_view binding, double next) {
    id = binding;
    value = next;
    ++count;
  }

  void activate(std::string_view id) {
    action = id;
    ++activations;
  }
};

plainroot_ui_rect_v1 bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 result{sizeof(result), 0, 0, 0, 0};
  (void)plainroot_ui_widget_bounds_v1(widget, &result);
  return result;
}

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root) {
  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768},
                             std::pair{599, 768}, std::pair{600, 768}};
  for (const auto& [width, height] : sizes) {
    if (!fixture::layout(context, width, height)) return false;
    const bool compact = width < 600;
    const auto* wide = named(root, "Wide heading");
    const auto* narrow = named(root, "Compact heading");
    const auto* details = named(root, "Wide details");
    const auto first = bounds(wide);
    const auto second = bounds(details);
    if ((narrow != nullptr) != compact || (wide != nullptr) == compact ||
        (!compact && (!details || first.y != second.y || second.x < first.x + first.width + 23)) ||
        !named(root, "Name") || !named(root, "Preferences") || !named(root, "Scrollable note")) {
      std::cerr << "Unexpected branch, layout, or nested content at width " << width << '\n';
      return false;
    }
  }
  return true;
}

bool exercise_containers(plainroot_ui_context* context, const plainroot_ui_widget* root,
                         const BindingEvents& events, bool rtl) {
  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768},
                             std::pair{599, 768}, std::pair{600, 768}};
  const auto tight = [](float left, float right) { return std::abs(left - right) < 0.1F; };
  const auto inline_gap = [rtl](const auto& first, const auto& second) {
    return rtl ? first.x - second.x - second.width : second.x - first.x - first.width;
  };
  if (!fixture::layout(context, 390, 844) ||
      !fixture::activate(root, "First control", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS))
    return false;
  const auto* focused = named(root, "First control", PLAINROOT_UI_WIDGET_BUTTON);
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v5 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v5(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v5(context, &theme) != PLAINROOT_UI_RESULT_OK)
      return false;
    for (const auto& [width, height] : sizes) {
      if (!fixture::layout(context, width, height)) return false;
      const auto one = bounds(named(root, "Summary one"));
      const auto two = bounds(named(root, "Summary two"));
      const auto three = bounds(named(root, "Summary three"));
      const auto alpha = bounds(named(root, "Alpha WWWWWWWWWWWWWWWWWW"));
      const auto beta = bounds(named(root, "Beta WWWWWWWWWWWWWWWWWW"));
      const auto first = bounds(focused);
      const auto second = bounds(named(root, "Second control"));
      plainroot_ui_accessibility_info_v1 info{};
      info.struct_size = sizeof(info);
      const bool grid_layout = tight(one.width, (width - 14) * 0.5F) && tight(one.y, two.y) &&
          tight(inline_gap(one, two), 14) && tight(three.x, one.x) && tight(three.y - one.y - one.height, 20);
      const bool same_row = alpha.width + beta.width + 16 <= width;
      const bool wrap_layout = alpha.width > 0 && beta.width > 0 &&
          (same_row ? tight(alpha.y, beta.y) && tight(inline_gap(alpha, beta), 16)
                    : tight(beta.y - alpha.y - alpha.height, 18));
      const bool adaptive_layout = width < 600 ? tight(second.y - first.y - first.height, 24)
          : tight(first.y, second.y) && tight(inline_gap(first, second), 24);
      const bool retains_focus = plainroot_ui_widget_accessibility_v1(focused, &info) == PLAINROOT_UI_RESULT_OK &&
          (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED);
      if (!grid_layout || !wrap_layout || !adaptive_layout || !retains_focus) {
        std::cerr << "Unexpected layout at " << width << " with theme " << preset
                  << " and direction " << (rtl ? "RTL" : "LTR")
                  << ". Grid " << grid_layout << ", wrap " << wrap_layout << ", adaptive box " << adaptive_layout
                  << ", focus " << retains_focus << ", adaptive gaps " << inline_gap(first, second)
                  << " inline and " << second.y - first.y - first.height << " vertically, wrap gap "
                  << inline_gap(alpha, beta) << " and row delta " << beta.y - alpha.y << '\n';
        return false;
      }
    }
  }
  const plainroot_ui_event_v1 down{sizeof(down), PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_KEY_ENTER, 0, 0, 0};
  const plainroot_ui_event_v1 up{sizeof(up), PLAINROOT_UI_EVENT_KEY_UP, PLAINROOT_UI_KEY_ENTER, 0, 0, 0};
  return plainroot_ui_context_handle_event_v1(context, &down) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_context_handle_event_v1(context, &up) == PLAINROOT_UI_RESULT_OK &&
      events.activations == 1 && events.action == "first";
}

bool exercise_form(plainroot_ui_context* context, const plainroot_ui_widget* root,
                   const BindingEvents& events, const auto& validate) {
  const auto* slider = named(root, "Volume", PLAINROOT_UI_WIDGET_SLIDER);
  const auto* stepper = named(root, "Volume adjustment", PLAINROOT_UI_WIDGET_NUMBER_STEPPER);
  double value = 0;
  const plainroot_ui_event_v1 increment{sizeof(increment), PLAINROOT_UI_EVENT_KEY_DOWN,
                                       PLAINROOT_UI_KEY_RIGHT, 0, 0, 0};
  return slider && stepper &&
      plainroot_ui_slider_get_value_v1(slider, &value) == PLAINROOT_UI_RESULT_OK && value == 0.5 &&
      fixture::activate(root, "Volume", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, PLAINROOT_UI_WIDGET_SLIDER) &&
      plainroot_ui_context_handle_event_v1(context, &increment) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_number_stepper_get_value_v1(stepper, &value) == PLAINROOT_UI_RESULT_OK &&
      value == 0.75 && events.count == 1 && events.id == "number_volume" && events.value == 0.75 &&
      validate(false) && fixture::activate(root, "Session name", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS,
          PLAINROOT_UI_WIDGET_TEXT_FIELD) &&
      plainroot_ui_context_insert_text_v1(context, "Demo", 4) == PLAINROOT_UI_RESULT_OK && validate(true);
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en",
              rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

bool test_cpp(bool rtl) {
  auto context = context_for(rtl);
  if (!context) return false;
  plainroot_generated_view::Host host{};
  BindingEvents events;
  host.data = &events;
  host.number_changed = [](void* data, std::string_view binding, double value) {
    static_cast<BindingEvents*>(data)->changed(binding, value);
  };
  host.action = [](void* data, std::string_view action) {
    static_cast<BindingEvents*>(data)->activate(action);
  };
  auto* view = plainroot_generated_view::create(context.get(), host);
  if (!view || plainroot_ui_context_set_root_v1(context.get(), view) != PLAINROOT_UI_RESULT_OK) return false;
  const bool passed = exercise_containers(context.get(), view, events, rtl) &&
      (rtl || (exercise(context.get(), view) && exercise_form(context.get(), view, events,
          [&](bool expected) { return plainroot_generated_view::validate(host) == expected; })));
  if (!passed) std::cerr << "C++ form did not synchronize the numeric binding and validate input\n";
  (void)plainroot_ui_widget_destroy_subtree_v1(view);
  return passed;
}

#ifdef TEST_LUA_EXPORT
bool test_lua(const char* path, bool rtl) {
  auto context = context_for(rtl);
  if (!context) return false;
  auto* root = plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  BindingEvents events;
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.user_data = &events;
  options.action = [](void* data, const char* id, std::uint32_t size) {
    static_cast<BindingEvents*>(data)->activate({id, size});
  };
  std::array<char, 512> error{};
  plainroot_toolkit_lua_view* view = nullptr;
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options,
        &view, error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const auto changed = [](void* data, const char* binding, std::uint32_t size, double value) {
    static_cast<BindingEvents*>(data)->changed({binding, size}, value);
  };
  const auto validate = [&](bool expected) {
    std::uint32_t valid = 0;
    return plainroot_toolkit_lua_view_validate_v1(view, &valid, error.data(), error.size()) ==
        PLAINROOT_TOOLKIT_LUA_RESULT_OK && (valid != 0) == expected;
  };
  const bool passed = exercise_containers(context.get(), root, events, rtl) &&
      (rtl || (plainroot_toolkit_lua_view_set_number_changed_v1(view, changed, &events,
          error.data(), error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
          exercise(context.get(), root) && exercise_form(context.get(), root, events, validate)));
  if (!passed) std::cerr << "Lua form did not synchronize the numeric binding and validate input\n";
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  if (!test_cpp(false) || !test_cpp(true)) return 1;
#ifdef TEST_LUA_EXPORT
  if (argc != 2 || !test_lua(argv[1], false) || !test_lua(argv[1], true)) return 1;
#else
  (void)argc;
  (void)argv;
#endif
}
