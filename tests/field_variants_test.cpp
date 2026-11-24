#include "field_variants_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/render/render.h>
#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace {

struct Events {
  std::vector<std::string> actions;
  std::vector<std::pair<std::string, std::string>> edits;
};

bool send_key(plainroot_ui_context* context, uint32_t type, uint32_t key, uint32_t modifiers = 0) {
  const plainroot_ui_event_v1 event{sizeof(event), type, key, modifiers, 0, 0};
  return plainroot_ui_context_handle_event_v1(context, &event) == PLAINROOT_UI_RESULT_OK;
}

bool press(plainroot_ui_context* context, uint32_t key, uint32_t modifiers = 0) {
  return send_key(context, PLAINROOT_UI_EVENT_KEY_DOWN, key, modifiers) &&
      send_key(context, PLAINROOT_UI_EVENT_KEY_UP, key, modifiers);
}

std::string_view value(const plainroot_ui_widget* widget) {
  const char* text = nullptr;
  uint32_t size = 0;
  if (plainroot_ui_text_field_get_text_v1(widget, &text, &size) != PLAINROOT_UI_RESULT_OK || !text) return {};
  return {text, size};
}

using Glyph = std::tuple<uint32_t, float, float, float>;

std::optional<std::vector<Glyph>> painted_glyphs(plainroot_ui_context* context) {
  std::unique_ptr<plainroot_render_command_list_v2, decltype(&plainroot_render_command_list_v2_destroy)>
      commands(plainroot_render_command_list_v2_create(), plainroot_render_command_list_v2_destroy);
  if (!commands || plainroot_ui_context_emit_v1(context, commands.get()) != PLAINROOT_UI_RESULT_OK)
    return std::nullopt;
  std::vector<Glyph> glyphs;
  for (size_t index = 0; index < plainroot_render_command_list_v2_count(commands.get()); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    command.base.struct_size = sizeof(command.base);
    if (!plainroot_render_command_list_v2_get(commands.get(), index, &command)) return std::nullopt;
    for (size_t i = 0; i < plainroot_render_text_layout_glyph_count(command.layout); ++i) {
      plainroot_render_text_glyph_v1 glyph{};
      glyph.struct_size = sizeof(glyph);
      if (!plainroot_render_text_layout_glyph_v1(command.layout, i, &glyph)) return std::nullopt;
      glyphs.emplace_back(glyph.glyph_id, command.base.x + glyph.x, command.base.y + glyph.y, glyph.advance_x);
    }
  }
  return glyphs;
}

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root, const Events& events) {
  constexpr auto role = PLAINROOT_UI_WIDGET_TEXT_FIELD;
  constexpr auto focus = PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS;
  constexpr auto down = PLAINROOT_UI_EVENT_KEY_DOWN;
  constexpr auto up = PLAINROOT_UI_EVENT_KEY_UP;
  using fixture::named;
  const auto* search = named(root, "Find files", role);
  const auto* password = named(root, "Access code", role);
  if (!search || !password || value(search) != "draft" || !value(password).empty() ||
      !events.actions.empty() || !events.edits.empty()) return false;

  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v1(context, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto& [width, height] : sizes)
      if (!fixture::layout(context, width, height)) return false;
  }

  if (!fixture::activate(root, "Find files", focus, role) || !press(context, PLAINROOT_UI_KEY_SELECT_ALL) ||
      plainroot_ui_context_insert_text_v1(context, "été", 5) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_context_insert_text_v1(context, "1234", 4) != PLAINROOT_UI_RESULT_OK || value(search) != "été" ||
      !press(context, PLAINROOT_UI_KEY_SELECT_ALL)) return false;
  const char* selection = nullptr;
  uint32_t size = 0;
  if (plainroot_ui_context_get_selection_v1(context, &selection, &size) != PLAINROOT_UI_RESULT_OK ||
      std::string_view(selection, size) != "été" ||
      !press(context, PLAINROOT_UI_KEY_ENTER, PLAINROOT_UI_MODIFIER_CONTROL) || !events.actions.empty() ||
      !send_key(context, down, PLAINROOT_UI_KEY_ENTER) || !fixture::activate(root, "Access code", focus, role) ||
      !send_key(context, down, PLAINROOT_UI_KEY_ENTER) || !send_key(context, up, PLAINROOT_UI_KEY_ENTER) ||
      !events.actions.empty() || !fixture::activate(root, "Find files", focus, role) ||
      !send_key(context, down, PLAINROOT_UI_KEY_ENTER) || !send_key(context, down, PLAINROOT_UI_KEY_ENTER) ||
      !events.actions.empty() || !send_key(context, up, PLAINROOT_UI_KEY_ENTER)) return false;

  if (!press(context, PLAINROOT_UI_KEY_TAB) ||
      plainroot_ui_context_insert_text_v1(context, "W9", 2) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_context_insert_text_v1(context, "123", 3) != PLAINROOT_UI_RESULT_OK ||
      value(password) != "W9" || !press(context, PLAINROOT_UI_KEY_SELECT_ALL) ||
      plainroot_ui_context_get_selection_v1(context, &selection, &size) != PLAINROOT_UI_RESULT_OK || size != 0 ||
      !press(context, PLAINROOT_UI_KEY_ENTER)) return false;
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(password, &info) != PLAINROOT_UI_RESULT_OK ||
      !(info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) || info.value_length != 0 ||
      events.actions != std::vector<std::string>{"workspace.find", "workspace.unlock"}) return false;

  if (!fixture::layout(context, 390, 844)) return false;
  const auto before = painted_glyphs(context);
  if (!before || before->empty() ||
      plainroot_ui_context_insert_text_v1(context, "ii", 2) != PLAINROOT_UI_RESULT_OK ||
      !press(context, PLAINROOT_UI_KEY_SELECT_ALL) || !fixture::layout(context, 390, 844) ||
      before != painted_glyphs(context)) {
    std::cerr << "Changing password letters of the same length must preserve the masked paint\n";
    return false;
  }
  return events.edits == std::vector<std::pair<std::string, std::string>>{
      {"value_1", "été"}, {"value_2", "W9"}, {"value_2", "ii"}};
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en",
              rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR), plainroot_ui_context_destroy};
}

bool run_cpp(bool rtl) {
  auto context = context_for(rtl);
  Events events;
  plainroot_generated_view::Host host{};
  host.data = &events;
  host.action = [](void* data, std::string_view name) { static_cast<Events*>(data)->actions.emplace_back(name); };
  host.text_changed = [](void* data, std::string_view name, std::string_view text) {
    static_cast<Events*>(data)->edits.emplace_back(name, text);
  };
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, events);
}

#ifdef TEST_LUA_EXPORT
bool run_lua(const char* path, bool rtl) {
  auto context = context_for(rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  Events events;
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.user_data = &events;
  options.action = [](void* data, const char* name, uint32_t size) {
    static_cast<Events*>(data)->actions.emplace_back(name, size);
  };
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, nullptr, &view,
        error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT || view ||
      !std::string_view(error.data()).contains("named field submissions without a host callback")) {
    if (view) (void)plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0);
    std::cerr << error.data() << '\n';
    return false;
  }
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options, &view,
        error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const auto changed = [](void* data, const char* name, uint32_t size, const char* text, uint32_t bytes) {
    static_cast<Events*>(data)->edits.emplace_back(std::string_view(name, size), std::string_view(text, bytes));
  };
  const char* text = nullptr;
  uint32_t size = 0;
  const bool passed = plainroot_toolkit_lua_view_set_string_changed_v1(view, changed, &events, nullptr, 0) ==
      PLAINROOT_TOOLKIT_LUA_RESULT_OK && exercise(context.get(), root, events) &&
      plainroot_toolkit_lua_view_get_string_v1(view, "value_2", 7, &text, &size, nullptr, 0) ==
          PLAINROOT_TOOLKIT_LUA_RESULT_OK && std::string_view(text, size) == "ii" &&
      plainroot_toolkit_lua_view_reset_binding_v1(view, "value_2", 7, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
      value(fixture::named(root, "Access code", PLAINROOT_UI_WIDGET_TEXT_FIELD)).empty();
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const bool rtl : {false, true}) {
    if (!run_cpp(rtl)) {
      std::cerr << "C++ field fixture failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !run_lua(argv[1], rtl)) {
      std::cerr << "Lua field fixture failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
