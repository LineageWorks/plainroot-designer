#include "paging_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>
#include <vector>

namespace {

struct Change {
  const plainroot_ui_widget* widget;
  uint32_t index;
  uint32_t count;
  bool operator==(const Change&) const = default;
};

using Changes = std::vector<Change>;

void changed(void* data, plainroot_ui_widget* widget, uint32_t index, uint32_t count) {
  static_cast<Changes*>(data)->push_back({widget, index, count});
}

bool page(const plainroot_ui_widget* widget, bool carousel, uint32_t index, uint32_t count) {
  uint32_t selected = 0, total = 0;
  const auto get = carousel ? plainroot_ui_carousel_get_active_v1 : plainroot_ui_pagination_get_page_v1;
  return get(widget, &selected, &total) == PLAINROOT_UI_RESULT_OK && selected == index && total == count;
}

bool key(plainroot_ui_context* context, uint32_t code) {
  for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    const plainroot_ui_event_v1 event{sizeof(event), type, code, 0, 0, 0};
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK) return false;
  }
  return true;
}

plainroot_ui_rect_v1 bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 rect{};
  rect.struct_size = sizeof(rect);
  (void)plainroot_ui_widget_bounds_v1(widget, &rect);
  return rect;
}

bool exercise(plainroot_ui_context* context, plainroot_ui_widget* pagination, plainroot_ui_widget* carousel, bool rtl) {
  const auto* earlier = fixture::named(pagination, "Earlier", PLAINROOT_UI_WIDGET_BUTTON);
  const auto* later = fixture::named(pagination, "Later", PLAINROOT_UI_WIDGET_BUTTON);
  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  if (!pagination || !carousel || !earlier || !later || !page(pagination, false, 1, 4) || !page(carousel, true, 1, 2))
    return false;
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    theme.reduced_motion = preset == PLAINROOT_UI_THEME_HIGH_CONTRAST;
    if (plainroot_ui_context_set_theme_v1(context, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto& [width, height] : sizes) {
      if (!fixture::layout(context, width, height) || (bounds(earlier).x > bounds(later).x) != rtl ||
          !page(pagination, false, 1, 4) || !page(carousel, true, 1, 2)) return false;
      const auto* visible = fixture::named(carousel, "Second highlight");
      if (!visible || bounds(visible).height <= 0 || bounds(fixture::named(carousel, "First highlight")).height != 0)
        return false;
    }
  }

  Changes changes;
  const auto verify = [&] {
    if (plainroot_ui_paged_widget_set_changed_v1(pagination, changed, &changes) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_paged_widget_set_changed_v1(carousel, changed, &changes) != PLAINROOT_UI_RESULT_OK ||
        !changes.empty() ||
        !fixture::activate(pagination, "Later", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ||
        !key(context, PLAINROOT_UI_KEY_SPACE) || !page(pagination, false, 2, 4) ||
        plainroot_ui_pagination_set_page_count_v1(pagination, 2) != PLAINROOT_UI_RESULT_OK ||
        !page(pagination, false, 1, 2) ||
        plainroot_ui_pagination_set_page_v1(pagination, 2) != PLAINROOT_UI_RESULT_INVALID_ARGUMENT ||
        plainroot_ui_pagination_set_page_count_v1(pagination, 0) != PLAINROOT_UI_RESULT_OK ||
        !page(pagination, false, 0, 0) || !fixture::layout(context, 390, 844) ||
        fixture::activate(pagination, "Later") ||
        !fixture::activate(carousel, "Previous slide", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ||
        !key(context, rtl ? PLAINROOT_UI_KEY_RIGHT : PLAINROOT_UI_KEY_LEFT) ||
        !fixture::layout(context, 390, 844) || !page(carousel, true, 0, 2) ||
        bounds(fixture::named(carousel, "First highlight")).height <= 0 ||
        bounds(fixture::named(carousel, "Second highlight")).height != 0 ||
        plainroot_ui_carousel_set_navigation_enabled_v1(carousel, 0) != PLAINROOT_UI_RESULT_OK ||
        fixture::activate(carousel, "Next slide") ||
        plainroot_ui_carousel_set_active_v1(carousel, 1) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_carousel_set_active_v1(carousel, 2) != PLAINROOT_UI_RESULT_INVALID_ARGUMENT ||
        plainroot_ui_carousel_clear_v1(carousel) != PLAINROOT_UI_RESULT_OK || !page(carousel, true, 0, 0))
      return false;
    return changes == Changes{{pagination, 2, 4}, {pagination, 1, 2}, {pagination, 0, 0},
                              {carousel, 0, 2}, {carousel, 1, 2}, {carousel, 0, 0}};
  };
  const bool passed = verify();
  (void)plainroot_ui_paged_widget_set_changed_v1(pagination, nullptr, nullptr);
  (void)plainroot_ui_paged_widget_set_changed_v1(carousel, nullptr, nullptr);
  return passed;
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en",
              rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

bool test_cpp(bool rtl) {
  auto context = context_for(rtl);
  plainroot_generated_view::Host host{};
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      !plainroot_generated_view::paged_widget(host, "missing") &&
      exercise(context.get(), plainroot_generated_view::paged_widget(host, "results"),
          plainroot_generated_view::paged_widget(host, "highlights"), rtl);
}

#ifdef TEST_LUA_EXPORT
bool test_lua(const char* path, bool rtl) {
  auto context = context_for(rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, nullptr, &view, error.data(), error.size()) !=
      PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const auto get = [&](std::string_view binding) {
    return plainroot_toolkit_lua_view_get_paged_widget_v1(view, binding.data(), binding.size());
  };
  const bool passed = !get("missing") && exercise(context.get(), get("results"), get("highlights"), rtl) &&
      plainroot_toolkit_lua_view_reload_v1(view, error.data(), error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
      page(get("results"), false, 1, 4) && page(get("highlights"), true, 1, 2);
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const bool rtl : {false, true}) {
    if (!test_cpp(rtl)) {
      std::cerr << "C++ pagination/carousel contract failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !test_lua(argv[1], rtl)) {
      std::cerr << "Lua pagination/carousel contract failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
