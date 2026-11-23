#include "nested_view.hpp"
#include "ui_fixture.hpp"

#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>

namespace {

using fixture::named;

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

bool test_cpp() {
  auto context = fixture::create_context();
  if (!context) return false;
  plainroot_generated_view::Host host{};
  auto* view = plainroot_generated_view::create(context.get(), host);
  if (!view || plainroot_ui_context_set_root_v1(context.get(), view) != PLAINROOT_UI_RESULT_OK) return false;
  const bool passed = exercise(context.get(), view);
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
  const bool passed = exercise(context.get(), root);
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
