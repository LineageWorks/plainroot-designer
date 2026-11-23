#include "nested_view.hpp"
#include "ui_fixture.hpp"

#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>

namespace {

using fixture::named;

struct BindingEvents {
  std::string id;
  double value = 0;
  int count = 0;

  void changed(std::string_view binding, double next) {
    id = binding;
    value = next;
    ++count;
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

bool test_cpp() {
  auto context = fixture::create_context();
  if (!context) return false;
  plainroot_generated_view::Host host{};
  BindingEvents events;
  host.data = &events;
  host.number_changed = [](void* data, std::string_view binding, double value) {
    static_cast<BindingEvents*>(data)->changed(binding, value);
  };
  auto* view = plainroot_generated_view::create(context.get(), host);
  if (!view || plainroot_ui_context_set_root_v1(context.get(), view) != PLAINROOT_UI_RESULT_OK) return false;
  const bool passed = exercise(context.get(), view) && exercise_form(context.get(), view, events,
      [&](bool expected) { return plainroot_generated_view::validate(host) == expected; });
  if (!passed) std::cerr << "C++ form did not synchronize the numeric binding and validate input\n";
  (void)plainroot_ui_widget_destroy_subtree_v1(view);
  return passed;
}

#ifdef TEST_LUA_EXPORT
bool test_lua(const char* path) {
  auto context = fixture::create_context();
  if (!context) return false;
  auto* root = plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  std::array<char, 512> error{};
  plainroot_toolkit_lua_view* view = nullptr;
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options,
        &view, error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  BindingEvents events;
  const auto changed = [](void* data, const char* binding, std::uint32_t size, double value) {
    static_cast<BindingEvents*>(data)->changed({binding, size}, value);
  };
  const auto validate = [&](bool expected) {
    std::uint32_t valid = 0;
    return plainroot_toolkit_lua_view_validate_v1(view, &valid, error.data(), error.size()) ==
        PLAINROOT_TOOLKIT_LUA_RESULT_OK && (valid != 0) == expected;
  };
  const bool passed = plainroot_toolkit_lua_view_set_number_changed_v1(view, changed, &events,
      error.data(), error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
      exercise(context.get(), root) && exercise_form(context.get(), root, events, validate);
  if (!passed) std::cerr << "Lua form did not synchronize the numeric binding and validate input\n";
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  if (!test_cpp()) return 1;
#ifdef TEST_LUA_EXPORT
  if (argc != 2 || !test_lua(argv[1])) return 1;
#else
  (void)argc;
  (void)argv;
#endif
}
