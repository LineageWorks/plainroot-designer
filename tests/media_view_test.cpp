#include "media_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/render/render.h>
#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

namespace {

using Commands = std::unique_ptr<plainroot_render_command_list_v2,
                                 decltype(&plainroot_render_command_list_v2_destroy)>;

std::vector<plainroot_render_command_v2> images(plainroot_ui_context* context, Commands& commands) {
  plainroot_render_command_list_v2_clear(commands.get());
  if (plainroot_ui_context_emit_v1(context, commands.get()) != PLAINROOT_UI_RESULT_OK) return {};
  std::vector<plainroot_render_command_v2> result;
  for (std::size_t index = 0; index < plainroot_render_command_list_v2_count(commands.get()); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    if (plainroot_render_command_list_v2_get(commands.get(), index, &command) &&
        command.base.type == PLAINROOT_RENDER_COMMAND_IMAGE)
      result.push_back(command);
  }
  return result;
}

bool full_image(const plainroot_render_command_v2& command) {
  return command.uv[0] == 0 && command.uv[1] == 0 && command.uv[2] == 1 && command.uv[3] == 1;
}

template<class Bind>
bool exercise(plainroot_ui_context* context, plainroot_ui_widget* root, Bind bind) {
  if (!fixture::named(root, "Sample artwork", PLAINROOT_UI_WIDGET_IMAGE) ||
      !fixture::named(root, "Image detail", PLAINROOT_UI_WIDGET_IMAGE) ||
      !fixture::named(root, "Previous section", PLAINROOT_UI_WIDGET_ICON))
    return false;
  size_t count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(root, &count) != PLAINROOT_UI_RESULT_OK || count != 3)
    return false;
  Commands commands(plainroot_render_command_list_v2_create(), plainroot_render_command_list_v2_destroy);
  if (!commands || !fixture::layout(context, 390, 844) || !images(context, commands).empty() ||
      bind("missing", 42, 120, 40) || bind("artwork", 42, 0, 40) ||
      !bind("artwork", 42, 120, 40) || !bind("detail", 88, 20, 120))
    return false;
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v1(context, &theme) != PLAINROOT_UI_RESULT_OK)
      return false;
    for (const auto& [width, height] : {std::pair{390, 844}, {768, 1024}, {1366, 768}}) {
      if (!fixture::layout(context, width, height)) return false;
      const auto rendered = images(context, commands);
      if (rendered.size() != 3 || rendered[0].image_id != 42 || rendered[1].image_id != 42 ||
          rendered[2].image_id != 88 || !full_image(rendered[0]) || full_image(rendered[1]) ||
          !full_image(rendered[2]) ||
          std::abs(rendered[0].base.width - rendered[0].base.height * 3.0F) > 0.01F ||
          std::abs(rendered[1].base.height - 96.0F) > 0.01F ||
          std::abs(rendered[2].base.height - 64.0F) > 0.01F)
        return false;
    }
  }
  if (!bind("artwork", 0, 1, 1) || !fixture::layout(context, 390, 844)) return false;
  const auto remaining = images(context, commands);
  return remaining.size() == 1 && remaining.front().image_id == 88;
}

fixture::Context context_for(const char* language, bool rtl) {
  return {plainroot::designer::create_context(language, rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

bool test_cpp(const char* language, bool rtl) {
  auto context = context_for(language, rtl);
  plainroot_generated_view::Host host{};
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  const auto bind = [&](std::string_view resource, plainroot_render_image_id id, uint32_t width, uint32_t height) {
    return plainroot_generated_view::set_image_resource(host, resource, id, width, height);
  };
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, bind);
}

#ifdef TEST_LUA_EXPORT
bool test_lua(const char* path, const char* language, bool rtl) {
  auto context = context_for(language, rtl);
  auto* parent = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!parent || plainroot_ui_context_set_root_v1(context.get(), parent) != PLAINROOT_UI_RESULT_OK) return false;
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), parent, path, nullptr, &view, error.data(), error.size()) !=
      PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const auto bind = [&](std::string_view resource, plainroot_render_image_id id, uint32_t width, uint32_t height) {
    return plainroot_toolkit_lua_view_set_image_resource_v1(view, resource.data(), resource.size(),
        id, width, height) == PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  };
  const bool passed = exercise(context.get(), plainroot_toolkit_lua_view_get_root_v1(view), bind) &&
      plainroot_toolkit_lua_view_reload_v1(view, error.data(), error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
      exercise(context.get(), plainroot_toolkit_lua_view_get_root_v1(view), bind);
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const auto& [language, rtl] : {std::pair{"en", false}, {"de", false}, {"ru", false},
                                      {"ar", true}, {"he", true}}) {
    if (!test_cpp(language, rtl)) {
      std::cerr << "C++ image and icon parity failed for " << language << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !test_lua(argv[1], language, rtl)) {
      std::cerr << "Lua image and icon parity failed for " << language << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
