#include "switcher_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/ui/motion.h>
#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>

namespace {

bool laid_out(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  return plainroot_ui_widget_bounds_v1(widget, &bounds) == PLAINROOT_UI_RESULT_OK &&
      bounds.width > 0 && bounds.height > 0;
}

bool focused(const plainroot_ui_widget* widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK &&
      (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0;
}

bool motion(plainroot_ui_context* context, float seconds, bool running) {
  uint32_t redraw = 0;
  uint32_t active = 0;
  return plainroot_ui_context_advance_animations_v1(context, seconds, &redraw, &active) ==
      PLAINROOT_UI_RESULT_OK && (active != 0) == running;
}

bool set_theme(plainroot_ui_context* context, uint32_t preset, bool reduced = false) {
  plainroot_ui_theme_v1 theme{};
  theme.struct_size = sizeof(theme);
  if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK) return false;
  theme.reduced_motion = reduced;
  return plainroot_ui_context_set_theme_v1(context, &theme) == PLAINROOT_UI_RESULT_OK;
}

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root,
              const auto& select, const auto& read) {
  constexpr std::string_view binding = "workspace_mode";
  constexpr auto role = PLAINROOT_UI_WIDGET_VIEW_SWITCHER;
  using fixture::named;
  const auto *switcher = named(root, "Workspace pages", role);
  const auto *status = named(root, "Status pages", role);
  if (!switcher || !status || !named(root, "Unfinished pages", role) ||
      select("missing", 0) || select(binding, 2) || select("page_7", 0))
    return false;

  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    if (!set_theme(context, preset)) return false;
    for (const auto& [width, height] : sizes)
      if (!fixture::layout(context, width, height) || !read(binding, 1) ||
          !laid_out(named(switcher, "Inspect", PLAINROOT_UI_WIDGET_BUTTON)) ||
          named(switcher, "Draft", PLAINROOT_UI_WIDGET_TEXT_FIELD))
        return false;
  }
  if (!select("page_4", 1) || !read("page_4", 1) || !read(binding, 1) ||
      !fixture::layout(context, 1366, 768) || !named(status, "Busy") || !motion(context, 0.0F, false))
    return false;

  auto* inspect = const_cast<plainroot_ui_widget*>(named(switcher, "Inspect", PLAINROOT_UI_WIDGET_BUTTON));
  if (!fixture::activate(switcher, "Inspect", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ||
      !motion(context, 1.0F, false) || !select(binding, 0) || !read(binding, 0) ||
      !motion(context, 0.05F, true) || !fixture::layout(context, 1366, 768) ||
      !laid_out(inspect) || focused(inspect) ||
      plainroot_ui_widget_accessibility_perform_action_v1(inspect, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ==
          PLAINROOT_UI_RESULT_OK)
    return false;

  const auto* draft = named(switcher, "Draft", PLAINROOT_UI_WIDGET_TEXT_FIELD);
  if (!draft || !fixture::activate(switcher, "Draft", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS,
          PLAINROOT_UI_WIDGET_TEXT_FIELD) ||
      plainroot_ui_context_insert_text_v1(context, "!", 1) != PLAINROOT_UI_RESULT_OK ||
      !motion(context, 0.3F, false) || !fixture::layout(context, 1366, 768) || laid_out(inspect))
    return false;

  if (!set_theme(context, PLAINROOT_UI_THEME_LIGHT, true) || !select(binding, 1) ||
      !fixture::layout(context, 1366, 768) || !read(binding, 1) ||
      !motion(context, 0.0F, false) || laid_out(draft) || focused(draft) ||
      !select(binding, 0) || !fixture::layout(context, 1366, 768) || !motion(context, 0.0F, false) ||
      !laid_out(draft) || laid_out(inspect))
    return false;
  const char* text = nullptr;
  uint32_t size = 0;
  return draft == named(switcher, "Draft", PLAINROOT_UI_WIDGET_TEXT_FIELD) &&
      plainroot_ui_text_field_get_text_v1(draft, &text, &size) == PLAINROOT_UI_RESULT_OK &&
      std::string_view(text, size).size() == 5 && std::string_view(text, size).contains('!');
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en",
              rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

bool run_cpp(bool rtl) {
  auto context = context_for(rtl);
  plainroot_generated_view::Host host{};
  host.action = [](void*, std::string_view) {};
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  const auto select = [&](std::string_view name, uint32_t index) {
    return plainroot_generated_view::select_page(host, name, index) == PLAINROOT_UI_RESULT_OK;
  };
  const auto read = [&](std::string_view name, uint32_t expected) {
    uint32_t index = 0;
    return plainroot_generated_view::active_page(host, name, &index) == PLAINROOT_UI_RESULT_OK && index == expected;
  };
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, select, read);
}

#ifdef TEST_LUA_EXPORT
bool run_lua(const char* path, bool rtl) {
  auto context = context_for(rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.action = [](void*, const char*, uint32_t) {};
  std::array<char, 512> error{};
  plainroot_toolkit_lua_view* view = nullptr;
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options, &view,
        error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const auto select = [&](std::string_view name, uint32_t index) {
    return plainroot_toolkit_lua_view_select_page_v1(view, name.data(), name.size(), index) ==
        PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  };
  const auto read = [&](std::string_view name, uint32_t expected) {
    uint32_t index = 0;
    return plainroot_toolkit_lua_view_get_active_page_v1(view, name.data(), name.size(), &index) ==
        PLAINROOT_TOOLKIT_LUA_RESULT_OK && index == expected;
  };
  const bool passed = exercise(context.get(), root, select, read);
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const bool rtl : {false, true}) {
    if (!run_cpp(rtl)) {
      std::cerr << "C++ page fixture failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !run_lua(argv[1], rtl)) {
      std::cerr << "Lua page fixture failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
