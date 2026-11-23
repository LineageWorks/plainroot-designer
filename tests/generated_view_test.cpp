#include "generated_view.hpp"
#include "ui_fixture.hpp"

#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>

namespace {

using fixture::activate;
using fixture::create_context;
using fixture::named;

struct State {
  plainroot_ui_context* context = nullptr;
  bool slot_found = false;
  bool theme = false;
  std::string action;
  std::string text;
};

void attach(State& state, plainroot_ui_widget* slot) {
  auto* native = plainroot_ui_label_create_v1(
      state.context, "Host-provided notes", 19, PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
  state.slot_found = native && plainroot_ui_widget_add_child_v1(slot, native) == PLAINROOT_UI_RESULT_OK;
}

bool exercise(State& state, plainroot_ui_widget* root) {
  if (!fixture::layout(state.context, 390, 844) || !fixture::layout(state.context, 768, 1024) ||
      !fixture::layout(state.context, 1366, 768))
    return false;
  const bool slot = state.slot_found && named(root, "Host-provided notes");
  const bool focus = activate(root, "Display name", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS,
                              PLAINROOT_UI_WIDGET_TEXT_FIELD);
  const bool text = plainroot_ui_context_insert_text_v1(state.context, "X", 1) == PLAINROOT_UI_RESULT_OK;
  const bool switch_action = activate(root, "Dark theme", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT);
  const bool apply = activate(root, "Apply", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT);
  const bool passed = slot && focus && text && switch_action && apply &&
      state.action == "form.apply" && state.theme && state.text.contains('X');
  if (!passed)
    std::cerr << "slot=" << slot << " focus=" << focus << " text=" << text
              << " switch=" << switch_action << " apply=" << apply
              << " action=" << state.action << " checked=" << state.theme
              << " text binding=" << state.text << '\n';
  return passed;
}

bool test_cpp() {
  auto context = create_context();
  if (!context) {
    std::cerr << "Could not create the native view test context\n";
    return false;
  }
  State state{};
  state.context = context.get();
  plainroot_generated_view::Host host{};
  host.data = &state;
  host.action = [](void* data, std::string_view value) { static_cast<State*>(data)->action = value; };
  host.text_changed = [](void* data, std::string_view id, std::string_view value) {
    if (id == "value_2") static_cast<State*>(data)->text = value;
  };
  host.toggle_changed = [](void* data, std::string_view id, bool value) {
    if (id == "value_3") static_cast<State*>(data)->theme = value;
  };
  host.slot = [](void* data, std::string_view id, plainroot_ui_widget* slot) {
    if (id == "markdown_5") attach(*static_cast<State*>(data), slot);
  };
  auto* view = plainroot_generated_view::create(context.get(), host);
  const bool passed = view &&
      plainroot_ui_context_set_root_v1(context.get(), view) == PLAINROOT_UI_RESULT_OK &&
      exercise(state, view);
  if (view) (void)plainroot_ui_widget_destroy_subtree_v1(view);
  return passed;
}

#ifdef TEST_LUA_EXPORT
bool test_lua(const char* path) {
  auto context = create_context();
  if (!context) return false;
  auto* parent = plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
  if (!parent || plainroot_ui_context_set_root_v1(context.get(), parent) != PLAINROOT_UI_RESULT_OK)
    return false;
  State state{};
  state.context = context.get();
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.user_data = &state;
  options.action = [](void* data, const char* action, std::uint32_t size) {
    static_cast<State*>(data)->action.assign(action, size);
  };
  std::array<char, 512> error{};
  plainroot_toolkit_lua_view* raw = nullptr;
  if (plainroot_toolkit_lua_view_create_v1(context.get(), parent, path, &options,
          &raw, error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const auto destroy = [](plainroot_toolkit_lua_view* value) {
    (void)plainroot_toolkit_lua_view_destroy_v1(value, nullptr, 0);
  };
  const std::unique_ptr<plainroot_toolkit_lua_view, decltype(destroy)> view(raw, destroy);
  if (auto* slot = plainroot_toolkit_lua_view_get_slot_v1(view.get(), "markdown_5", 10))
    attach(state, slot);
  if (!fixture::layout(context.get(), 390, 844))
    return false;
  const bool actions = state.slot_found && named(parent, "Host-provided notes") &&
      activate(parent, "Display name", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS,
               PLAINROOT_UI_WIDGET_TEXT_FIELD) &&
      plainroot_ui_context_insert_text_v1(context.get(), "X", 1) == PLAINROOT_UI_RESULT_OK &&
      activate(parent, "Dark theme", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) &&
      activate(parent, "Apply", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) &&
      state.action == "form.apply";
  const char* text = nullptr;
  std::uint32_t length = 0;
  std::uint32_t checked = 0;
  return actions && plainroot_toolkit_lua_view_get_string_v1(view.get(), "value_2", 7,
      &text, &length, error.data(), error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
      text && std::string_view(text, length).contains('X') &&
      plainroot_toolkit_lua_view_get_boolean_v1(view.get(), "value_3", 7,
          &checked, error.data(), error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && checked == 1;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  if (!test_cpp()) {
    std::cerr << "The generated C++ view did not preserve the host action, bindings, and slot\n";
    return 1;
  }
#ifdef TEST_LUA_EXPORT
  if (argc != 2 || !test_lua(argv[1])) {
    std::cerr << "The generated Lua view did not preserve the host action, bindings, and slot\n";
    return 1;
  }
#else
  (void)argc;
  (void)argv;
#endif
}
