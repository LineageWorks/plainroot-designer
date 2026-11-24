#include "attachments_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/render/commands.hpp>
#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>

namespace {

using namespace std::chrono_literals;
constexpr std::string_view notes = "Add private notes to the report.\nCheck recipients before sharing.";
constexpr std::string_view translated_notes = "أضف الملاحظات إلى التقرير.\nراجع المستلمين قبل المشاركة.";

struct HostState {
  bool rtl = false;
  unsigned exports = 0;
  std::string translated;

  std::string_view translate(std::string_view text, std::string_view key) {
    if (rtl && key == "Designer badge description 1") text = "ثلاث عمليات تصدير معلقة";
    if (rtl && key == "Designer badge label 1") text = "٣";
    if (rtl && key == "Designer tooltip 3") text = "خيارات التصدير";
    if (rtl && key == "Designer tooltip details 3") text = translated_notes;
    translated.assign(text);
    return translated;
  }
};

bool near(float first, float second) { return std::abs(first - second) < 0.1F; }

plainroot_ui_rect_v1 bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 rect{};
  rect.struct_size = sizeof(rect);
  (void)plainroot_ui_widget_visual_bounds_v1(widget, &rect);
  return rect;
}

std::string_view description(const plainroot_ui_widget* widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(widget, &info) != PLAINROOT_UI_RESULT_OK || !info.description_utf8)
    return {};
  return {info.description_utf8, info.description_length};
}

bool key(plainroot_ui_context* context, uint32_t symbol) {
  for (const uint32_t type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    const plainroot_ui_event_v1 event{sizeof(event), type, symbol, 0, 0, 0};
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK) return false;
  }
  return true;
}

bool focus(const plainroot_ui_widget* widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK &&
      (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0;
}

struct Paint {
  plainroot_ui_rect_v1 dot{};
  plainroot_ui_rect_v1 badge{};
  plainroot_ui_rect_v1 tooltip{};
  unsigned badge_text = 0;
};

bool paint(plainroot_ui_context* context, const plainroot_ui_theme_v5& theme, Paint& result) {
  result = {};
  plainroot::render::CommandListV2 commands;
  float badge[4]{}, badge_text[4]{}, tooltip[4]{};
  if (!commands.valid() || plainroot_ui_context_emit_v1(context, commands.native_handle()) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_theme_color_v5(&theme, PLAINROOT_UI_COLOR_TERTIARY_V3, badge) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_theme_color_v5(&theme, PLAINROOT_UI_COLOR_ON_TERTIARY_V3, badge_text) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_theme_color_v5(&theme, PLAINROOT_UI_COLOR_INVERSE_SURFACE_V3, tooltip) != PLAINROOT_UI_RESULT_OK)
    return false;
  for (std::size_t index = 0; index < commands.size(); ++index) {
    plainroot::render::CommandV2 command{};
    if (!commands.get(index, &command)) return false;
    const auto& base = command.base;
    const plainroot_ui_rect_v1 rectangle{sizeof(rectangle), base.x, base.y, base.width, base.height};
    if (base.type == PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT && base.has_clip &&
        near(base.clip_height, 16) && std::equal(std::begin(badge_text), std::end(badge_text), base.color))
      ++result.badge_text;
    if (base.type != PLAINROOT_RENDER_COMMAND_RECTANGLE) continue;
    if (std::equal(std::begin(badge), std::end(badge), base.color)) {
      if (near(base.height, 6)) result.dot = rectangle;
      if (near(base.height, 16)) result.badge = rectangle;
    }
    if (std::equal(std::begin(tooltip), std::end(tooltip), base.color)) result.tooltip = rectangle;
  }
  return true;
}

bool tick(plainroot_ui_context* context) {
  uint32_t redraw = 0, active = 0;
  return plainroot_ui_context_advance_animations_v1(context, 0, &redraw, &active) == PLAINROOT_UI_RESULT_OK;
}

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root, HostState& host) {
  const auto* button = fixture::named(root, "Export report", PLAINROOT_UI_WIDGET_BUTTON);
  const auto* inbox = fixture::named(root, "Open inbox", PLAINROOT_UI_WIDGET_BUTTON);
  const auto* toggle = fixture::named(root, "Include notes", PLAINROOT_UI_WIDGET_SWITCH);
  const auto* checkbox = fixture::named(root, "Include source", PLAINROOT_UI_WIDGET_CHECKBOX);
  if (!button || !inbox || !toggle || !checkbox ||
      description(button) != (host.rtl ? "ثلاث عمليات تصدير معلقة" : "Three pending exports") ||
      description(inbox) != "New messages" || description(toggle) != (host.rtl ? translated_notes : notes) ||
      description(checkbox) != "Attach the original files") return false;

  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  plainroot_ui_theme_v5 theme{};
  theme.struct_size = sizeof(theme);
  Paint rendered;
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    if (plainroot_ui_theme_default_v5(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v5(context, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto& [width, height] : sizes) {
      if (!fixture::layout(context, width, height) || !paint(context, theme, rendered) || rendered.dot.width != 6 ||
          rendered.badge.width < 16 || rendered.badge_text != 1 || rendered.tooltip.width != 0 ||
          !near(host.rtl ? rendered.badge.x : rendered.badge.x + rendered.badge.width, host.rtl ? 0 : width) ||
          !near(host.rtl ? rendered.dot.x : rendered.dot.x + rendered.dot.width, host.rtl ? 0 : width) ||
          rendered.badge.y < 0) return false;
    }
  }
  if (!fixture::layout(context, 390, 844)) return false;
  const auto target = bounds(button);
  const plainroot_ui_event_v1 pointer{sizeof(pointer), PLAINROOT_UI_EVENT_POINTER_MOVE, 0, 0,
      target.x + target.width * 0.5F, target.y + target.height * 0.5F};
  if (plainroot_ui_context_handle_event_v1(context, &pointer) != PLAINROOT_UI_RESULT_OK || !tick(context) ||
      !fixture::layout(context, 390, 844) || !paint(context, theme, rendered) || rendered.tooltip.width != 0)
    return false;
  std::this_thread::sleep_for(550ms);
  if (!tick(context) || !fixture::layout(context, 390, 844) || !paint(context, theme, rendered) ||
      rendered.tooltip.width <= 0 || rendered.tooltip.y < target.y + target.height ||
      !key(context, PLAINROOT_UI_KEY_ESCAPE) || !fixture::layout(context, 390, 844) ||
      !paint(context, theme, rendered) || rendered.tooltip.width != 0 || host.exports != 0) return false;

  for (const auto* widget : {button, inbox, toggle})
    if (!key(context, PLAINROOT_UI_KEY_TAB) || !focus(widget)) return false;
  if (!tick(context) || !fixture::layout(context, 390, 844) || !paint(context, theme, rendered) ||
      rendered.tooltip.width != 0) return false;
  std::this_thread::sleep_for(550ms);
  return tick(context) && fixture::layout(context, 390, 844) && paint(context, theme, rendered) &&
      rendered.tooltip.height > 45 && key(context, PLAINROOT_UI_KEY_ESCAPE) && focus(toggle) &&
      fixture::layout(context, 390, 844) && paint(context, theme, rendered) && rendered.tooltip.width == 0 &&
      fixture::activate(root, "Export report", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT,
                        PLAINROOT_UI_WIDGET_BUTTON) && host.exports == 1;
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en",
      rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR), plainroot_ui_context_destroy};
}

bool scaled_tooltip() {
  auto context = context_for(false);
  plainroot_ui_theme_v5 theme{};
  theme.struct_size = sizeof(theme);
  if (!context || plainroot_ui_theme_default_v5(PLAINROOT_UI_THEME_LIGHT, &theme) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_context_set_theme_v5(context.get(), &theme) != PLAINROOT_UI_RESULT_OK) return false;
  auto* viewport = plainroot_ui_scroll_area_create_v1(context.get(), 390, 340, 0);
  auto* padding = plainroot_ui_padding_create_v1(context.get(), 24, 220, 24, 24, 0);
  auto* button = plainroot_ui_button_create_v1(context.get(), "Scaled", 6, 0, nullptr, nullptr);
  if (!viewport || !padding || !button ||
      plainroot_ui_scroll_area_set_content_size_v1(viewport, 600, 500) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_scroll_area_set_content_scale_v1(viewport, 0.5F) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_tooltip_v1(button, "At the visible anchor", 21) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(padding, button) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(viewport, padding) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_context_set_root_v1(context.get(), viewport) != PLAINROOT_UI_RESULT_OK ||
      !fixture::layout(context.get(), 390, 340)) return false;
  const auto anchor = bounds(button);
  const plainroot_ui_event_v1 hover{sizeof(hover), PLAINROOT_UI_EVENT_POINTER_MOVE, 0, 0,
      anchor.x + anchor.width * 0.5F, anchor.y + anchor.height * 0.5F};
  if (plainroot_ui_context_handle_event_v1(context.get(), &hover) != PLAINROOT_UI_RESULT_OK || !tick(context.get()))
    return false;
  std::this_thread::sleep_for(550ms);
  Paint rendered;
  const bool placed = tick(context.get()) && fixture::layout(context.get(), 390, 340) &&
      paint(context.get(), theme, rendered) && rendered.tooltip.width > 0 &&
      near(rendered.tooltip.y + rendered.tooltip.height + 8, anchor.y) &&
      near(rendered.tooltip.x + rendered.tooltip.width * 0.5F, anchor.x + anchor.width * 0.5F);
  if (!placed) std::cerr << "Scaled anchor: " << anchor.x << ',' << anchor.y << ' '
                        << anchor.width << 'x' << anchor.height << "; tooltip: "
                        << rendered.tooltip.x << ',' << rendered.tooltip.y << ' '
                        << rendered.tooltip.width << 'x' << rendered.tooltip.height << '\n';
  return placed;
}

bool run_cpp(bool rtl) {
  auto context = context_for(rtl);
  HostState state{.rtl = rtl, .translated = {}};
  plainroot_generated_view::Host host{};
  host.data = &state;
  host.action = [](void* data, std::string_view action) {
    if (action == "report.export") ++static_cast<HostState*>(data)->exports;
  };
  host.translate = [](void* data, std::string_view text, std::string_view key) {
    return static_cast<HostState*>(data)->translate(text, key);
  };
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, state);
}

#ifdef TEST_LUA_EXPORT
bool run_lua(const char* path, bool rtl) {
  auto context = context_for(rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  HostState state{.rtl = rtl, .translated = {}};
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.user_data = &state;
  options.action = [](void* data, const char* name, uint32_t size) {
    if (std::string_view(name, size) == "report.export") ++static_cast<HostState*>(data)->exports;
  };
  options.translate = [](void* data, const char* text, uint32_t size, const char* key, uint32_t key_size, uint32_t* length) {
    const auto message = static_cast<HostState*>(data)->translate({text, size},
        key ? std::string_view(key, key_size) : std::string_view{});
    *length = static_cast<uint32_t>(message.size());
    return message.data();
  };
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options, &view,
        error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const bool passed = exercise(context.get(), root, state);
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  if (!scaled_tooltip()) {
    std::cerr << "Tooltip did not follow a scaled anchor\n";
    return 1;
  }
  for (const bool rtl : {false, true}) {
    if (!run_cpp(rtl)) {
      std::cerr << "C++ attached properties failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !run_lua(argv[1], rtl)) {
      std::cerr << "Lua attached properties failed in " << (rtl ? "RTL" : "LTR") << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
