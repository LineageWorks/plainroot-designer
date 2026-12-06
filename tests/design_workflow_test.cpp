#include "cpp_import.hpp"
#include "design_files.hpp"
#include "designer_ui.hpp"
#include "ui_fixture.hpp"

#include <plainroot/ui/content.h>
#include <plainroot/render/render.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <iostream>
#include <set>

namespace {

using namespace plainroot::designer;

struct TemporaryDirectory {
  std::filesystem::path path;
  ~TemporaryDirectory() {
    if (path.empty()) return;
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }
};

plainroot_ui_rect_v1 widget_bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 result{};
  result.struct_size = sizeof(result);
  (void)plainroot_ui_widget_bounds_v1(widget, &result);
  return result;
}

plainroot_ui_rect_v1 visual_bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 result{};
  result.struct_size = sizeof(result);
  (void)plainroot_ui_widget_visual_bounds_v1(widget, &result);
  return result;
}

bool select_workspace_view(plainroot_ui_context* context, const plainroot_ui_widget* root,
                           std::string_view name, float width, float height) {
  if (const auto* picker = fixture::named(root, "Workspace view", PLAINROOT_UI_WIDGET_DROPDOWN)) {
    return plainroot_ui_dropdown_set_open_v1(const_cast<plainroot_ui_widget*>(picker), 1) ==
            PLAINROOT_UI_RESULT_OK && fixture::layout(context, width, height) &&
        fixture::activate(picker, name, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT, PLAINROOT_UI_WIDGET_LIST_BOX_OPTION) &&
        fixture::layout(context, width, height);
  }
  return fixture::activate(root, name, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT,
                           PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION) && fixture::layout(context, width, height);
}

bool palette_items_have_descriptions(const plainroot_ui_widget* parent, std::size_t& count) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(parent, &info) != PLAINROOT_UI_RESULT_OK) return false;
  if (info.role == PLAINROOT_UI_WIDGET_LIST_BOX_OPTION) {
    ++count;
    return info.description_utf8 && info.description_length > 0 &&
        std::string_view(info.description_utf8, info.description_length) !=
            std::string_view(info.name_utf8, info.name_length);
  }
  std::size_t children = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(parent, &children) != PLAINROOT_UI_RESULT_OK) return false;
  for (std::size_t index = 0; index < children; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(parent, index, &child) != PLAINROOT_UI_RESULT_OK ||
        !palette_items_have_descriptions(child, count)) return false;
  }
  return true;
}

bool drag(plainroot_ui_context* context, const plainroot_ui_widget* from,
          const plainroot_ui_widget* to, float destination_y,
          float width = 1366, float height = 768, std::string_view hint = {}) {
  if (!from || !to) return false;
  const auto source = visual_bounds(from);
  const auto target = visual_bounds(to);
  const float x = target.x + target.width / 2;
  const float y = target.y + target.height * destination_y;
  const plainroot_ui_event_v1 events[]{
      {sizeof(plainroot_ui_event_v1), PLAINROOT_UI_EVENT_POINTER_DOWN, 0, 0,
       source.x + source.width / 2, source.y + source.height / 2},
      {sizeof(plainroot_ui_event_v1), PLAINROOT_UI_EVENT_POINTER_MOVE, 0, 0, x, y},
      {sizeof(plainroot_ui_event_v1), PLAINROOT_UI_EVENT_POINTER_UP, 0, 0, x, y},
  };
  for (const auto& event : events) {
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK ||
        !fixture::layout(context, width, height))
      return false;
    if (event.type == PLAINROOT_UI_EVENT_POINTER_MOVE && !hint.empty()) {
      const plainroot_ui_widget* root = nullptr;
      if (plainroot_ui_context_get_accessibility_root_v1(context, &root) != PLAINROOT_UI_RESULT_OK ||
          !fixture::named(root, hint)) {
        std::cerr << "Expected placement hint " << hint << '\n';
        return false;
      }
      std::unique_ptr<plainroot_render_command_list_v2, decltype(&plainroot_render_command_list_v2_destroy)>
          commands(plainroot_render_command_list_v2_create(), plainroot_render_command_list_v2_destroy);
      if (!commands || plainroot_ui_context_emit_v1(context, commands.get()) != PLAINROOT_UI_RESULT_OK) return false;
      const float edge = hint.starts_with("Drop after") ? target.y + target.height - 2 : target.y;
      bool marker = false;
      for (std::size_t index = 0; index < plainroot_render_command_list_v2_count(commands.get()); ++index) {
        plainroot_render_command_v2 command{};
        command.struct_size = sizeof(command);
        command.base.struct_size = sizeof(command.base);
        if (!plainroot_render_command_list_v2_get(commands.get(), index, &command)) return false;
        const auto& rect = command.base;
        marker |= rect.type == PLAINROOT_RENDER_COMMAND_RECTANGLE &&
            std::abs(rect.x - target.x) < 0.01F && std::abs(rect.y - edge) < 0.01F &&
            std::abs(rect.width - target.width) < 0.01F && rect.height == 2.0F;
      }
      if (marker != hint.starts_with("Drop ")) {
        std::cerr << "Unexpected placement marker for " << hint << '\n';
        return false;
      }
    }
  }
  return true;
}

bool check_responsive_layout(plainroot_ui_context* context, DesignerUi& ui, const std::string& path) {
  ui.open(path);
  const plainroot_ui_widget* root = nullptr;
  if (plainroot_ui_context_get_accessibility_root_v1(context, &root) != PLAINROOT_UI_RESULT_OK) return false;
  for (const auto& [width, height] : {std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}}) {
    ui.resize(width);
    if (!fixture::layout(context, width, height)) return false;
    const auto activate = [&](std::string_view name, std::uint32_t role) {
      return fixture::activate(root, name, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT, role) &&
          fixture::layout(context, width, height);
    };
    if (!fixture::named(root, "Preview viewport") &&
        !activate("Widgets", PLAINROOT_UI_WIDGET_BUTTON)) return false;
    if (!select_workspace_view(context, root, "Blueprint", width, height)) return false;
    const auto* toolbar = fixture::named(root, "Workspace toolbar", PLAINROOT_UI_WIDGET_TOOLBAR);
    const auto* export_png = fixture::named(toolbar, "Export PNG…", PLAINROOT_UI_WIDGET_BUTTON);
    const auto toolbar_bounds = widget_bounds(toolbar);
    const auto export_bounds = widget_bounds(export_png);
    if (!export_png || export_bounds.width <= 0 || export_bounds.height <= 0 ||
        export_bounds.x < toolbar_bounds.x || export_bounds.y < toolbar_bounds.y ||
        export_bounds.x + export_bounds.width > toolbar_bounds.x + toolbar_bounds.width ||
        export_bounds.y + export_bounds.height > toolbar_bounds.y + toolbar_bounds.height) {
      std::cerr << "Export PNG must fit in the Blueprint toolbar at " << width << 'x' << height << '\n';
      return false;
    }
    const auto* outline = fixture::named(root, "Outline", PLAINROOT_UI_WIDGET_TREE);
    const auto select = [&](std::string_view name) {
      return fixture::activate(outline, name, PLAINROOT_UI_ACCESSIBILITY_ACTION_SELECT,
                               PLAINROOT_UI_WIDGET_TREE_ITEM) && fixture::layout(context, width, height);
    };
    const auto viewport_action = [&](std::initializer_list<std::uint32_t> keys) {
      if (!activate("Viewport size", PLAINROOT_UI_WIDGET_BUTTON)) return false;
      for (const auto key : keys) {
        for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
          const plainroot_ui_event_v1 event{sizeof(event), static_cast<std::uint32_t>(type), key, 0, 0, 0};
          if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK ||
              !fixture::layout(context, width, height)) return false;
        }
      }
      return true;
    };

    constexpr std::string_view reveal = "Reveal hidden widget in outline";
    if (!select("Outer switch") || !fixture::named(root, "Narrow branch below 844") ||
        fixture::named(root, reveal) || !select("Inner wide") || !fixture::named(root, reveal) ||
        !fixture::named(root, "Narrow branch below 844") ||
        !select_workspace_view(context, root, "Preview", width, height) ||
        fixture::named(toolbar, "Export PNG…", PLAINROOT_UI_WIDGET_BUTTON) ||
        !activate(reveal, PLAINROOT_UI_WIDGET_BUTTON)) return false;
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    const auto* hidden = fixture::named(outline, "Inner wide", PLAINROOT_UI_WIDGET_TREE_ITEM);
    if (plainroot_ui_widget_accessibility_v1(hidden, &info) != PLAINROOT_UI_RESULT_OK ||
        !(info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) ||
        !fixture::named(root, "Outer switch / Inner switch / Inner wide", PLAINROOT_UI_WIDGET_LABEL) ||
        !activate("Rotate viewport", PLAINROOT_UI_WIDGET_BUTTON) ||
        !fixture::named(root, "844 × 390", PLAINROOT_UI_WIDGET_LABEL) ||
        !fixture::named(root, "Narrow branch below 900") || !fixture::named(root, reveal)) return false;

    const auto* page = fixture::named(root, "Rendered design");
    if (!select("Inner narrow") || fixture::named(root, reveal) ||
        !fixture::named(page, "Inner narrow", PLAINROOT_UI_WIDGET_LABEL) ||
        !select("Outer switch") || !fixture::named(root, "Wide branch at 844 and above") ||
        !activate("Rotate viewport", PLAINROOT_UI_WIDGET_BUTTON)) return false;
    if (!viewport_action({PLAINROOT_UI_KEY_END, PLAINROOT_UI_KEY_UP, PLAINROOT_UI_KEY_ENTER}) ||
        !fixture::named(root, "844 × 844", PLAINROOT_UI_WIDGET_LABEL) ||
        !fixture::named(root, "Wide branch at 844 and above") ||
        !viewport_action({PLAINROOT_UI_KEY_END, PLAINROOT_UI_KEY_UP, PLAINROOT_UI_KEY_UP, PLAINROOT_UI_KEY_ENTER}) ||
        !fixture::named(root, "843 × 844", PLAINROOT_UI_WIDGET_LABEL) ||
        !fixture::named(root, "Narrow branch below 844") ||
        !viewport_action({PLAINROOT_UI_KEY_HOME, PLAINROOT_UI_KEY_ENTER}) ||
        !fixture::named(root, "390 × 844", PLAINROOT_UI_WIDGET_LABEL)) return false;
  }
  return true;
}

bool check_highlighted_source(plainroot_ui_context* context, plainroot_ui_widget* code,
                              std::string_view source, int width, int height) {
  plainroot_ui_widget* text = nullptr;
  std::string selected(source.size(), '\0');
  std::size_t length = 0;
  if (plainroot_ui_code_block_get_text_widget_v1(code, &text) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_code_block_select_range_v1(code, source.size(), 0) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_rich_text_get_selection_v1(text, selected.data(), selected.size(), &length) !=
          PLAINROOT_UI_RESULT_OK || length != source.size() || selected != source ||
      plainroot_ui_code_block_select_range_v1(code, 0, 0) != PLAINROOT_UI_RESULT_OK ||
      !fixture::layout(context, width, height)) return false;

  std::unique_ptr<plainroot_render_command_list_v2, decltype(&plainroot_render_command_list_v2_destroy)>
      commands(plainroot_render_command_list_v2_create(), plainroot_render_command_list_v2_destroy);
  if (!commands || plainroot_ui_context_emit_v1(context, commands.get()) != PLAINROOT_UI_RESULT_OK) return false;
  const auto bounds = widget_bounds(code);
  std::set<std::array<float, 4>> colors;
  for (std::size_t index = 0; index < plainroot_render_command_list_v2_count(commands.get()); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    command.base.struct_size = sizeof(command.base);
    if (!plainroot_render_command_list_v2_get(commands.get(), index, &command)) return false;
    const auto& item = command.base;
    if (command.layout && item.x >= bounds.x && item.x < bounds.x + bounds.width &&
        item.y >= bounds.y && item.y < bounds.y + bounds.height)
      colors.insert({item.color[0], item.color[1], item.color[2], item.color[3]});
  }
  return colors.size() >= 3;
}

bool check_code_navigation(plainroot_ui_context* context, const Document& document) {
  constexpr int width = 1366;
  constexpr int height = 768;
  const plainroot_ui_widget* root = nullptr;
  const auto sources = generate_views(document);
  if (!sources || plainroot_ui_context_get_accessibility_root_v1(context, &root) != PLAINROOT_UI_RESULT_OK)
    return false;
  const auto activate = [&](std::string_view name, std::uint32_t role,
                            std::uint32_t action = PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) {
    return fixture::activate(root, name, action, role) && fixture::layout(context, width, height);
  };
  for (const bool lua : {false, true}) {
    if (!activate("Outer switch", PLAINROOT_UI_WIDGET_TREE_ITEM, PLAINROOT_UI_ACCESSIBILITY_ACTION_SELECT) ||
        !activate("Show widget code", PLAINROOT_UI_WIDGET_BUTTON)) return false;
    if (lua && !activate("Lua", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION)) return false;
    const auto& ranges = lua ? sources->lua_ranges : sources->cpp_ranges;
    const auto parent = std::ranges::find(ranges, 1, &NodeSourceRange::node);
    const auto child = std::ranges::find(ranges, 4, &NodeSourceRange::node);
    const auto& source = lua ? sources->lua : sources->cpp;
    auto* code = const_cast<plainroot_ui_widget*>(
        fixture::named(root, "Generated code", PLAINROOT_UI_WIDGET_SCROLL_AREA));
    std::size_t anchor = 0;
    std::size_t cursor = 0;
    if (parent == ranges.end() || child == ranges.end() || !code ||
        plainroot_ui_code_block_get_selection_v1(code, &anchor, &cursor) != PLAINROOT_UI_RESULT_OK ||
        anchor != parent->end || cursor != parent->begin ||
        !check_highlighted_source(context, code, source, width, height) ||
        plainroot_ui_code_block_select_range_v1(code, child->begin + 1, child->begin + 1) != PLAINROOT_UI_RESULT_OK ||
        !activate("Reveal widget in Blueprint", PLAINROOT_UI_WIDGET_BUTTON)) return false;
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    const auto* row = fixture::named(root, "Inner narrow", PLAINROOT_UI_WIDGET_TREE_ITEM);
    if (plainroot_ui_widget_accessibility_v1(row, &info) != PLAINROOT_UI_RESULT_OK ||
        !(info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) ||
        !fixture::named(root, "Outer switch / Inner switch / Inner narrow", PLAINROOT_UI_WIDGET_LABEL)) return false;
  }
  return true;
}

bool check_problems(const std::string& design_path, const std::string& markdown_path, std::uint32_t direction) {
  fixture::Context context{create_context(direction == PLAINROOT_UI_TEXT_RTL ? "ar" : "en", direction),
      plainroot_ui_context_destroy};
  if (!context) return false;
  DesignerUi ui(context.get(), direction);
  if (!ui.build()) return false;
  struct Profile { int width; int height; std::uint32_t theme; };
  constexpr Profile profiles[]{{390, 844, PLAINROOT_UI_THEME_LIGHT}, {768, 1024, PLAINROOT_UI_THEME_DARK},
      {1366, 768, PLAINROOT_UI_THEME_HIGH_CONTRAST}};
  for (const auto& [width, height, preset] : profiles) {
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v1(context.get(), &theme) != PLAINROOT_UI_RESULT_OK) return false;
    ui.open(design_path);
    ui.resize(width);
    const auto layout = [&] { return fixture::layout(context.get(), width, height); };
    const plainroot_ui_widget* root = nullptr;
    if (!layout() || plainroot_ui_context_get_accessibility_root_v1(context.get(), &root) != PLAINROOT_UI_RESULT_OK)
      return false;
    const auto act = [&](std::string_view name, std::uint32_t role = PLAINROOT_UI_WIDGET_BUTTON) {
      return fixture::activate(root, name, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT, role) && layout();
    };
    const auto focused = [&](std::string_view name, std::uint32_t role) {
      plainroot_ui_accessibility_info_v1 info{};
      info.struct_size = sizeof(info);
      constexpr auto visible_focus = PLAINROOT_UI_WIDGET_STATE_FOCUSED | PLAINROOT_UI_WIDGET_STATE_SHOWING;
      return plainroot_ui_widget_accessibility_v1(fixture::named(root, name, role), &info) == PLAINROOT_UI_RESULT_OK &&
          (info.state & visible_focus) == visible_focus;
    };
    const auto key = [&](std::uint32_t symbol) {
      for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
        const plainroot_ui_event_v1 event{sizeof(event), type, symbol, 0, 0, 0};
        if (plainroot_ui_context_handle_event_v1(context.get(), &event) != PLAINROOT_UI_RESULT_OK || !layout())
          return false;
      }
      return true;
    };
    if (!act("Problems") || !fixture::named(root, "No problems in this view.") ||
        !key(PLAINROOT_UI_KEY_ESCAPE) || !focused("Problems", PLAINROOT_UI_WIDGET_BUTTON) ||
        !select_workspace_view(context.get(), root, "Blueprint", width, height) || !act("Inspect selection")) return false;
    auto* caption = const_cast<plainroot_ui_widget*>(
        fixture::named(root, "Widget label", PLAINROOT_UI_WIDGET_TEXT_FIELD));
    if (plainroot_ui_widget_set_text_v1(caption, "", 0) != PLAINROOT_UI_RESULT_OK ||
        !act("Apply properties") || !select_workspace_view(context.get(), root, "Code", width, height) ||
        !act("Problems") || !fixture::named(root, "Widget label\nEnter a widget label.") ||
        !focused("Go to problem", PLAINROOT_UI_WIDGET_BUTTON) || !key(PLAINROOT_UI_KEY_ENTER) ||
        !focused("Widget label", PLAINROOT_UI_WIDGET_TEXT_FIELD) ||
        !fixture::named(root, "Example button", PLAINROOT_UI_WIDGET_BUTTON)) return false;
    const char* draft = nullptr;
    std::uint32_t length = 0;
    if (plainroot_ui_text_field_get_text_v1(caption, &draft, &length) != PLAINROOT_UI_RESULT_OK || length != 0 ||
        plainroot_ui_widget_set_text_v1(caption, "Updated button", 14) != PLAINROOT_UI_RESULT_OK ||
        !act("Apply properties") || !act("Problems") || !fixture::named(root, "No problems in this view."))
      return false;

    ui.open(markdown_path);
    if (!layout() || !act("Problems")) return false;
#ifdef DESIGNER_WITH_MARKDOWN
    if (!fixture::named(root, "No problems in this view.")) return false;
#else
    if (!fixture::named(root, "Example Markdown\nMarkdown preview is unavailable. plainroot-ui-mdviewer") ||
        !key(PLAINROOT_UI_KEY_ENTER) || !focused("Sample Markdown", PLAINROOT_UI_WIDGET_TEXT_AREA)) return false;
#endif
  }
  return true;
}

bool check_split_workspace(const std::string& path, const Document& design, std::uint32_t direction) {
  fixture::Context context{create_context(direction == PLAINROOT_UI_TEXT_RTL ? "ar" : "en", direction),
      plainroot_ui_context_destroy};
  if (!context) return false;
  DesignerUi ui(context.get(), direction);
  if (!ui.build()) return false;
  ui.open(path);
  const plainroot_ui_widget* root = nullptr;
  if (plainroot_ui_context_get_accessibility_root_v1(context.get(), &root) != PLAINROOT_UI_RESULT_OK) return false;
  int width = 390;
  int height = 844;
  const auto layout = [&] { return fixture::layout(context.get(), width, height); };
  const auto resize = [&](int next_width, int next_height) {
    width = next_width;
    height = next_height;
    ui.resize(width);
    return layout();
  };
  const auto activate = [&](std::string_view name, std::uint32_t role = PLAINROOT_UI_WIDGET_BUTTON) {
    return fixture::activate(root, name, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT, role) && layout();
  };
  const auto state = [](const plainroot_ui_widget* widget, std::uint32_t expected) {
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK &&
        (info.state & expected) == expected;
  };
  constexpr auto area = PLAINROOT_UI_WIDGET_SCROLL_AREA;
  const auto code_view = [&] { return fixture::named(root, "Generated code", area); };
  const auto preview = [&] { return fixture::named(root, "Preview viewport", area); };
  const auto toggle = [&] { return fixture::named(root, "Preview beside code", PLAINROOT_UI_WIDGET_BUTTON); };
  const auto is_split = [&](bool expected) {
    if (!state(code_view(), PLAINROOT_UI_WIDGET_STATE_SHOWING) ||
        state(preview(), PLAINROOT_UI_WIDGET_STATE_SHOWING) != expected) {
      std::cerr << "Unexpected pane visibility at " << width << " × " << height
                << " with split " << expected << ": preview "
                << state(preview(), PLAINROOT_UI_WIDGET_STATE_SHOWING) << ", code "
                << state(code_view(), PLAINROOT_UI_WIDGET_STATE_SHOWING) << '\n';
      return false;
    }
    if (!expected) return true;
    const auto preview_rect = widget_bounds(preview());
    const auto code_rect = widget_bounds(code_view());
    return preview_rect.width >= 400.0F && code_rect.width >= 400.0F &&
        (direction == PLAINROOT_UI_TEXT_RTL ? preview_rect.x >= code_rect.x + code_rect.width
                                         : code_rect.x >= preview_rect.x + preview_rect.width);
  };
  if (!resize(390, 844) || !select_workspace_view(context.get(), root, "Code", width, height) ||
      !is_split(false) || state(toggle(), PLAINROOT_UI_WIDGET_STATE_SHOWING) || !resize(768, 1024) || !is_split(false) ||
      !resize(1100, 768) || !is_split(false) ||
      !activate("Widgets") || !is_split(true) || !activate("Widgets") || !is_split(false) ||
      !resize(1151, 768) || !is_split(false) || !resize(1152, 768) || !is_split(true) ||
      !resize(1366, 768) || !is_split(true) ||
      !state(toggle(), PLAINROOT_UI_WIDGET_STATE_CHECKED)) {
    std::cerr << "The split preference or pane widths are incorrect at " << width << " × " << height << '\n';
    return false;
  }

  const auto key = [&](std::uint32_t keycode) {
    for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
      const plainroot_ui_event_v1 event{sizeof(event), type, keycode, 0, 0, 0};
      if (plainroot_ui_context_handle_event_v1(context.get(), &event) != PLAINROOT_UI_RESULT_OK || !layout())
        return false;
    }
    return true;
  };
  const auto focus = [](const plainroot_ui_widget* widget) {
    return plainroot_ui_widget_accessibility_perform_action_v1(const_cast<plainroot_ui_widget*>(widget),
        PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) == PLAINROOT_UI_RESULT_OK;
  };
  const auto sources = generate_views(design);
  if (!sources) return false;
  const auto range = std::ranges::find(sources->cpp_ranges, 2, &NodeSourceRange::node);
  auto* code = const_cast<plainroot_ui_widget*>(code_view());
  plainroot_ui_widget* text = nullptr;
  std::size_t anchor = 0, cursor = 0;
  if (range == sources->cpp_ranges.end()) return false;
  const auto* widget = fixture::named(root, "Outer narrow – مرحبا", PLAINROOT_UI_WIDGET_CONTAINER);
  if (!focus(widget) || !key(PLAINROOT_UI_KEY_ENTER)) {
    std::cerr << "The visible widget in the split preview must accept keyboard selection\n";
    return false;
  }
  if (plainroot_ui_code_block_get_text_widget_v1(code, &text) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_code_block_get_selection_v1(code, &anchor, &cursor) != PLAINROOT_UI_RESULT_OK ||
      anchor != range->end || cursor != range->begin) {
    std::cerr << "Selecting a widget in the split preview must select its generated code. Expected "
              << range->begin << "–" << range->end << ", got " << cursor << "–" << anchor << '\n';
    return false;
  }
  if (!focus(text)) {
    std::cerr << "The generated source must remain focusable in the split layout\n";
    return false;
  }

  auto* split = const_cast<plainroot_ui_widget*>(fixture::named(root, "Preview and code", PLAINROOT_UI_WIDGET_SPLIT_PANE));
  if (plainroot_ui_split_pane_set_ratio_v1(split, 0.43F) != PLAINROOT_UI_RESULT_OK || !layout()) return false;
  const auto original_width = widget_bounds(preview()).width;
  auto* preview_scroll = const_cast<plainroot_ui_widget*>(preview());
  float x = 0, y = 0;
  if (plainroot_ui_scroll_area_set_content_scale_v1(preview_scroll, 1.25F) != PLAINROOT_UI_RESULT_OK || !layout() ||
      plainroot_ui_scroll_area_set_offset_v1(preview_scroll, 0, 52) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_scroll_area_set_offset_v1(code, 0, 46) != PLAINROOT_UI_RESULT_OK || !layout() ||
      !resize(768, 1024) || !is_split(false) || !resize(1366, 768) || !is_split(true) || code_view() != code ||
      !state(text, PLAINROOT_UI_WIDGET_STATE_FOCUSED | PLAINROOT_UI_WIDGET_STATE_SHOWING) ||
      plainroot_ui_code_block_get_selection_v1(code, &anchor, &cursor) != PLAINROOT_UI_RESULT_OK ||
      anchor != range->end || cursor != range->begin ||
      plainroot_ui_scroll_area_get_offset_v1(code, &x, &y) != PLAINROOT_UI_RESULT_OK || y != 46 ||
      plainroot_ui_scroll_area_get_offset_v1(preview_scroll, &x, &y) != PLAINROOT_UI_RESULT_OK || y != 52 ||
      std::abs(original_width - widget_bounds(preview()).width) > 0.5F) {
    std::cerr << "Reflow must retain the code selection, focus, scroll offsets, and divider ratio\n";
    return false;
  }

  if (!focus(fixture::named(root, "Viewport size", PLAINROOT_UI_WIDGET_BUTTON)) ||
      !resize(390, 844) || !is_split(false) || !state(text, PLAINROOT_UI_WIDGET_STATE_FOCUSED) ||
      !resize(1366, 768) || !is_split(true) || !activate("Inspect")) {
    std::cerr << "Focus must return to Code when the viewport controls disappear\n";
    return false;
  }
  auto* field = const_cast<plainroot_ui_widget*>(fixture::named(root, "Widget label", PLAINROOT_UI_WIDGET_TEXT_FIELD));
  if (plainroot_ui_widget_set_text_v1(field, "Draft label", 11) != PLAINROOT_UI_RESULT_OK ||
      !resize(768, 1024) || !is_split(false) || !state(field, PLAINROOT_UI_WIDGET_STATE_FOCUSED) ||
      !resize(1366, 768) || !is_split(true) || !state(field, PLAINROOT_UI_WIDGET_STATE_FOCUSED)) {
    std::cerr << "An open inspector must keep its focused field through both layouts\n";
    return false;
  }
  const char* draft = nullptr;
  std::uint32_t length = 0;
  if (plainroot_ui_text_field_get_text_v1(field, &draft, &length) != PLAINROOT_UI_RESULT_OK ||
      std::string_view(draft, length) != "Draft label" || !resize(768, 1024) || !activate("Close side sheet") ||
      !state(text, PLAINROOT_UI_WIDGET_STATE_FOCUSED) || !resize(1366, 768) ||
      !activate("Inspect") || !activate("Apply properties") ||
      !activate("Close side sheet") || !fixture::named(root, "Draft label", PLAINROOT_UI_WIDGET_LABEL)) return false;

  if (!activate("Preview beside code") || !is_split(false) ||
      !resize(390, 844) || !is_split(false) || !resize(1366, 768) || !is_split(false) ||
      !activate("Preview beside code") || !is_split(true)) return false;
  plainroot_ui_theme_v1 theme{};
  theme.struct_size = sizeof(theme);
  if (plainroot_ui_theme_default_v1(PLAINROOT_UI_THEME_HIGH_CONTRAST, &theme) != PLAINROOT_UI_RESULT_OK) return false;
  theme.font_size = 18;
  return plainroot_ui_context_set_theme_v1(context.get(), &theme) == PLAINROOT_UI_RESULT_OK && layout() &&
      is_split(true) && state(toggle(), PLAINROOT_UI_WIDGET_STATE_SHOWING) &&
      state(fixture::named(root, "Viewport size", PLAINROOT_UI_WIDGET_BUTTON), PLAINROOT_UI_WIDGET_STATE_SHOWING) &&
      state(fixture::named(root, "Export…", PLAINROOT_UI_WIDGET_BUTTON), PLAINROOT_UI_WIDGET_STATE_SHOWING);
}

bool check_application_settings(const std::string& path, std::string_view source) {
  if (write_design_file(path, source) != PLAINROOT_CORE_FS_OK) return false;
  fixture::Context context{create_context("he", PLAINROOT_UI_TEXT_RTL), plainroot_ui_context_destroy};
  if (!context) return false;
  DesignerUi ui(context.get(), PLAINROOT_UI_TEXT_RTL);
  if (!ui.build()) return false;
  ui.resize(390);
  ui.open(path);
  const plainroot_ui_widget* root = nullptr;
  const auto layout = [&] { return fixture::layout(context.get(), 390, 844); };
  const auto act = [&](std::string_view name) {
    return fixture::activate(root, name, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT, PLAINROOT_UI_WIDGET_BUTTON) && layout();
  };
  const auto widget = [&](std::string_view name, std::uint32_t role) {
    return const_cast<plainroot_ui_widget*>(fixture::named(root, name, role));
  };
  const auto choose = [&](std::string_view name, std::int32_t value) {
    return plainroot_ui_dropdown_set_value_v1(widget(name, PLAINROOT_UI_WIDGET_DROPDOWN), value) ==
        PLAINROOT_UI_RESULT_OK && layout();
  };
  const auto enter = [&](std::string_view name, std::string_view text, std::uint32_t role = PLAINROOT_UI_WIDGET_TEXT_FIELD) {
    return plainroot_ui_widget_set_text_v1(widget(name, role), text.data(), text.size()) ==
        PLAINROOT_UI_RESULT_OK && layout();
  };
  const auto has_text = [&](std::string_view name, std::string_view value) {
    const char* text = nullptr;
    std::uint32_t size = 0;
    return plainroot_ui_text_field_get_text_v1(widget(name, PLAINROOT_UI_WIDGET_TEXT_FIELD), &text, &size) ==
        PLAINROOT_UI_RESULT_OK && std::string_view(text, size) == value;
  };
  const auto key = [&](std::uint32_t symbol) {
    for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
      const plainroot_ui_event_v1 event{sizeof(event), static_cast<std::uint32_t>(type), symbol, 0, 0, 0};
      if (plainroot_ui_context_handle_event_v1(context.get(), &event) != PLAINROOT_UI_RESULT_OK || !layout()) return false;
    }
    return true;
  };
  const auto apply = [&] { return act("Apply shortcut"); };
  if (!layout() || plainroot_ui_context_get_accessibility_root_v1(context.get(), &root) != PLAINROOT_UI_RESULT_OK ||
      !act("Application settings") || !choose("Saved shortcuts", 2) || !has_text("Command ID", "dialog.details") ||
      !has_text("Shortcut", "Ctrl+D") || !enter("Command ID", "host.search") || !enter("Shortcut", "Ctrl+NotAKey") ||
      !apply() || !fixture::named(root, "Enter a shortcut such as Ctrl+Shift+H.") || !enter("Shortcut", "Ctrl+D") ||
      !apply() || !fixture::named(root, "This shortcut is already assigned to dialog.details in this scope.") ||
      !choose("Scope", 0) || !apply() || !choose("Saved shortcuts", 2) || !has_text("Command ID", "dialog.details") ||
      !enter("Shortcut", "") || !apply() || !act("Edit") || !key(PLAINROOT_UI_KEY_HOME) || !key(PLAINROOT_UI_KEY_ENTER) ||
      !has_text("Shortcut", "Ctrl+D") || !act("Edit") || !key(PLAINROOT_UI_KEY_HOME) || !key(PLAINROOT_UI_KEY_DOWN) ||
      !key(PLAINROOT_UI_KEY_ENTER)) return false;
  if (!has_text("About dialog title", "About Layout Lab") || !enter("About dialog title", "About our project") ||
      !enter("About logo resource ID", "../logo.png") || !act("Apply application settings") ||
      !fixture::named(root, "Use a resource ID starting with a letter or underscore.") ||
      !enter("About logo resource ID", "project_logo") || !act("Apply application settings") ||
      !enter("Credit role", "Support") || !act("Apply credit") || !fixture::named(root, "Enter the name to credit.") ||
      !enter("Credit name", "The support team") || !act("Apply credit") || !choose("About credits", 3) ||
      !has_text("Credit role", "Support") || !choose("About credits", 2) || !has_text("Credit role", "Testing") ||
      !act("Remove credit") || !choose("Application views", 2) || !choose("Dialog presentation", 3) ||
      !act("Apply application settings") || !fixture::named(root, "Choose a sheet for a dialog view that contains widgets.") ||
      !choose("Dialog presentation", 1) || !act("Apply application settings") || !choose("Application views", 4) ||
      !has_text("Confirm command ID", "document.keep") || !enter("Confirm command ID", "route.missing") ||
      !act("Apply application settings") || !fixture::named(root, "Enter a command ID or an existing route or dialog action.") ||
      !enter("Confirm command ID", "route.workspace") || !enter("Cancel command ID (optional)", "") ||
      !enter("Confirmation message", "Keep this draft?", PLAINROOT_UI_WIDGET_TEXT_AREA) ||
      !act("Apply application settings") || !choose("Application views", 0) || !act("Review view removal…") ||
      !fixture::named(root, "A confirmation button in Review draft (keep_changes) opens this view.") ||
      !act("Close side sheet") || !act("File") || !key(PLAINROOT_UI_KEY_HOME) ||
      !key(PLAINROOT_UI_KEY_DOWN) || !key(PLAINROOT_UI_KEY_DOWN) || !key(PLAINROOT_UI_KEY_ENTER)) return false;

  const auto saved = read_design_file(path);
  const auto result = saved ? decode_application(*saved) : std::nullopt;
  if (!result || result->shortcuts.size() != 3 || result->shortcuts[1].scope != "modal" ||
      result->shortcuts[1].command != "dialog.close" || result->shortcuts[2].command != "host.search" ||
      result->shortcuts[2].scope != "application" || result->shortcuts[2].chord != "Ctrl+D" ||
      result->about.title != "About our project" || result->about.logo_resource != "project_logo" ||
      result->about.credits.size() != 2 || result->about.credits[0].role != "Design" ||
      result->about.credits[1].role != "Support" || result->about.credits[1].name != "The support team" ||
      result->views[2].dialog.presentation != DialogPresentation::side_sheet ||
      result->views[4].dialog.presentation != DialogPresentation::confirmation ||
      result->views[4].dialog.message != "Keep this draft?" || result->views[4].dialog.confirm_action != "route.workspace" ||
      !result->views[4].dialog.cancel_action.empty()) return false;
  ui.open(path);
  return layout() && act("Application settings") && has_text("About logo resource ID", "project_logo") &&
      choose("About credits", 2) && has_text("Credit name", "The support team") &&
      choose("Application views", 4) && has_text("Confirm command ID", "route.workspace");
}

bool check_reusable_views(const std::string& path, ApplicationDesign project, int width, int height,
                          std::uint32_t direction) {
  auto& definition = project.views[3];
  definition.document.nodes.push_back({32, Kind::toggle, "Shared toggle", {}, {}, true});
  definition.document.nodes.push_back({33, Kind::column, "Shared column", {}, {}, false});
  definition.document.next_id = 34;
  definition.parameters.push_back({"enabled", 32, "checked"});
  definition.parameters.push_back({"gap", 33, "spacing"});
  const auto nested_index = static_cast<std::int32_t>(project.views.size());
  project.views.push_back({"nested", "Nested heading", ViewRole::partial, {}, {{43, "heading", 0, 0, {}}}, {}});
  project.views[1].instances.push_back({44, "nested", 0, 0, {}});
  const auto original = encode_application(project);
  if (!original || write_design_file(path, *original) != PLAINROOT_CORE_FS_OK) return false;

  fixture::Context context{create_context(direction == PLAINROOT_UI_TEXT_RTL ? "he" : "en", direction),
      plainroot_ui_context_destroy};
  if (!context) return false;
  DesignerUi ui(context.get(), direction);
  if (!ui.build()) return false;
  ui.resize(width);
  ui.open(path);
  const plainroot_ui_widget* root = nullptr;
  const auto layout = [&] { return fixture::layout(context.get(), width, height); };
  const auto act = [&](std::string_view name, std::uint32_t role = PLAINROOT_UI_WIDGET_BUTTON) {
    return fixture::activate(root, name, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT, role) && layout();
  };
  const auto select_view = [&](std::int32_t index) {
    auto* picker = const_cast<plainroot_ui_widget*>(fixture::named(root, "Application views", PLAINROOT_UI_WIDGET_DROPDOWN));
    return plainroot_ui_dropdown_set_value_v1(picker, index) == PLAINROOT_UI_RESULT_OK && layout();
  };
  const auto key = [&](std::uint32_t symbol) {
    for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
      const plainroot_ui_event_v1 event{sizeof(event), static_cast<std::uint32_t>(type), symbol, 0, 0, 0};
      if (plainroot_ui_context_handle_event_v1(context.get(), &event) != PLAINROOT_UI_RESULT_OK || !layout()) return false;
    }
    return true;
  };
  const auto review = [&] { return act("Application settings") && act("Review view removal…"); };
  const auto report = [&] { return fixture::named(root, "Review view removal", PLAINROOT_UI_WIDGET_CONTAINER); };
  const auto has = [&](std::string_view name) { return fixture::named(report(), name) != nullptr; };
  const auto state = [&](std::string_view name, std::uint32_t flags) {
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    return plainroot_ui_widget_accessibility_v1(fixture::named(report(), name, PLAINROOT_UI_WIDGET_BUTTON), &info) ==
        PLAINROOT_UI_RESULT_OK && (info.state & flags) == flags;
  };
  if (!layout() || plainroot_ui_context_get_accessibility_root_v1(context.get(), &root) != PLAINROOT_UI_RESULT_OK ||
      !review() || !has("This is the startup page. Choose another startup page first.") ||
      !has("Settings (settings) appears as a tab in this destination.") ||
      !has("Widget 12 “Return to workspace” in Settings (settings)") ||
      !state("Remove view", PLAINROOT_UI_WIDGET_STATE_DISABLED) || !act("Close side sheet") ||
      !select_view(2) || !review() || !has("Shortcut Ctrl+D binds dialog.details.") ||
      !has("Widget 3 “Open details” in Workspace (workspace)") || !state("Remove view", PLAINROOT_UI_WIDGET_STATE_DISABLED) ||
      !act("Close side sheet") || !select_view(3) || !review() || !has("Instance 41 in Workspace (workspace)") ||
      !has("Instance 42 in Workspace (workspace)") || !has("Instance 43 in Nested heading (nested)") ||
      !has("Settings (settings) uses this view through a reusable view.") ||
      !state("Remove view", PLAINROOT_UI_WIDGET_STATE_DISABLED) ||
      !state("Back to application settings", PLAINROOT_UI_WIDGET_STATE_FOCUSED) || !key(PLAINROOT_UI_KEY_ENTER) ||
      !act("Close side sheet") || read_design_file(path) != original) {
    std::cerr << "Removal review must name direct and nested uses and protect referenced views\n";
    return false;
  }

  const auto select_instance = [&](NodeId id) {
    auto* tree = const_cast<plainroot_ui_widget*>(fixture::named(root, "Outline", PLAINROOT_UI_WIDGET_TREE));
    return plainroot_ui_tree_set_selected_v1(tree, id) == PLAINROOT_UI_RESULT_OK && layout();
  };
  const auto save = [&] {
    return act("File") && key(PLAINROOT_UI_KEY_HOME) && key(PLAINROOT_UI_KEY_DOWN) &&
        key(PLAINROOT_UI_KEY_DOWN) && key(PLAINROOT_UI_KEY_ENTER);
  };
  const auto history = [&](bool redo) {
    return act("Edit") && key(PLAINROOT_UI_KEY_HOME) && (!redo || key(PLAINROOT_UI_KEY_DOWN)) && key(PLAINROOT_UI_KEY_ENTER);
  };
  const auto edit = [&] { return select_instance(41) && act("Edit instance overrides"); };
  const auto field = [&](std::string_view name) {
    return const_cast<plainroot_ui_widget*>(fixture::named(root, name, PLAINROOT_UI_WIDGET_TEXT_FIELD));
  };
  const auto set = [&](std::string_view name, std::string_view value) {
    return plainroot_ui_widget_set_text_v1(field(name), value.data(), value.size()) == PLAINROOT_UI_RESULT_OK && layout();
  };
  const auto rendered_label = [&](std::string_view name) {
    return fixture::named(fixture::named(root, "Rendered design"), name, PLAINROOT_UI_WIDGET_LABEL) != nullptr;
  };
  if (!select_view(0) || !select_workspace_view(context.get(), root, "Blueprint", width, height) || !edit() ||
      !set("caption", "First instance") || !act("Override gap", PLAINROOT_UI_WIDGET_SWITCH) || !set("gap", "9000") ||
      !act("Override enabled", PLAINROOT_UI_WIDGET_SWITCH) || !act("enabled", PLAINROOT_UI_WIDGET_SWITCH) ||
      !act("Apply overrides") || !rendered_label("Main heading") || !act("Problems") || !act("Go to problem") ||
      !fixture::named(root, "Instance overrides", PLAINROOT_UI_WIDGET_CONTAINER) ||
      !act("Edit shared definition") || !fixture::named(root, "Instance overrides", PLAINROOT_UI_WIDGET_CONTAINER) ||
      !set("gap", "16") || !act("Apply overrides") || !rendered_label("First instance") ||
      !rendered_label("Document heading") || !act("Close side sheet") ||
      !history(false) || !rendered_label("Main heading") || !history(true) || !rendered_label("First instance") || !save()) {
    std::cerr << "Typed instance edits must validate independently and protect a draft before opening the definition\n";
    return false;
  }
  const auto stored_bytes = read_design_file(path);
  const auto stored = stored_bytes ? decode_application(*stored_bytes) : std::nullopt;
  const auto stored_view = stored ? expand_view(*stored, stored->views.front()) : std::nullopt;
  const auto exported = stored_view ? generate_views(*stored_view) : std::nullopt;
  const std::map<std::string, Parameter> expected{{"caption", std::string("First instance")}, {"enabled", false}, {"gap", 16U}};
  ui.open(path);
  if (!stored || stored->views.front().instances.front().overrides != expected ||
      !exported || !exported->cpp.contains("First instance") || !exported->lua.contains("First instance") ||
      !layout() || !rendered_label("First instance") || !rendered_label("Document heading") ||
      !edit() || !act("Override caption", PLAINROOT_UI_WIDGET_SWITCH) || !act("Apply overrides") ||
      !rendered_label("Section heading") || !rendered_label("Document heading") ||
      !act("Edit shared definition") || !rendered_label("Section heading") || !select_view(0) ||
      !history(false) || !rendered_label("First instance")) {
    std::cerr << "Reopened instances must preserve overrides in preview and exports and be able to restore inheritance\n";
    return false;
  }

  const auto remove_instance = [&](NodeId id) {
    return select_instance(id) && act("Remove");
  };
  if (!remove_instance(41) || rendered_label("First instance") ||
      !fixture::named(root, "Document heading", PLAINROOT_UI_WIDGET_LABEL) || !remove_instance(42) ||
      !select_view(nested_index) || !remove_instance(43) || !select_view(3) || !review() || !has("You can undo the removal.") ||
      !state("Remove view", PLAINROOT_UI_WIDGET_STATE_ENABLED) || !act("Remove view") ||
      !fixture::named(root, "Configure", PLAINROOT_UI_WIDGET_BUTTON)) {
    std::cerr << "Removing a reusable occurrence must preserve other instances and allow subsequent view removal\n";
    return false;
  }
  const auto current_view = [&] {
    std::int32_t value = -1;
    std::uint32_t present = 0;
    const auto* picker = fixture::named(root, "Application views", PLAINROOT_UI_WIDGET_DROPDOWN);
    if (plainroot_ui_dropdown_get_value_v1(picker, &value, &present) != PLAINROOT_UI_RESULT_OK || !present) return -1;
    return value;
  };
  if (current_view() != 0 || !act("Close side sheet") || !act("Edit") || !key(PLAINROOT_UI_KEY_HOME) ||
      !key(PLAINROOT_UI_KEY_ENTER) || !select_view(3) || !fixture::named(root, "Section heading", PLAINROOT_UI_WIDGET_LABEL) ||
      !act("Edit") || !key(PLAINROOT_UI_KEY_HOME) || !key(PLAINROOT_UI_KEY_DOWN) || !key(PLAINROOT_UI_KEY_ENTER) ||
      current_view() != 0 || !save()) {
    std::cerr << "View removal must undo and redo as one edit and fall back to the startup page\n";
    return false;
  }
  const auto bytes = read_design_file(path);
  const auto updated = bytes ? decode_application(*bytes) : std::nullopt;
  return updated && !std::ranges::contains(updated->views, "heading", &ApplicationView::id) &&
      updated->views.front().instances.empty() && updated->views[1].instances.size() == 1 &&
      updated->views[1].instances.front().id == 44;
}

}  // namespace

int main(int argc, char** argv) {
  char directory[] = "/tmp/plainroot-designer-test-XXXXXX";
  if (!mkdtemp(directory)) return 1;
  TemporaryDirectory temporary{directory};
  const auto path = (temporary.path / "design.json").string();
  const auto empty = encode_document({});
  if (!empty || write_design_file(path, *empty) != PLAINROOT_CORE_FS_OK) return 1;

  Document responsive;
  responsive.nodes = {
      {.id = 1, .kind = Kind::responsive, .label = "Outer switch", .value = {}, .action = {}, .breakpoint = 844},
      {.id = 2, .kind = Kind::label, .label = "Outer narrow – مرحبا", .value = {}, .action = {}, .parent = 1},
      {.id = 3, .kind = Kind::responsive, .label = "Inner switch", .value = {}, .action = {}, .parent = 1,
       .breakpoint = 900},
      {.id = 4, .kind = Kind::label, .label = "Inner narrow", .value = {}, .action = {}, .parent = 3},
      {.id = 5, .kind = Kind::label, .label = "Inner wide", .value = {}, .action = {}, .parent = 3},
  };
  responsive.next_id = 6;
  const auto responsive_bytes = encode_document(responsive);
  const auto responsive_path = (temporary.path / "responsive.json").string();
  if (!responsive_bytes || write_design_file(responsive_path, *responsive_bytes) != PLAINROOT_CORE_FS_OK) return 1;

  const auto problems_path = (temporary.path / "problems.json").string();
  const auto markdown_problem_path = (temporary.path / "markdown-problem.json").string();
  const auto problem_design = encode_document({.nodes = {{.id = 1, .kind = Kind::button,
      .label = "Example button", .value = {}, .action = "example"}}, .next_id = 2});
  const auto markdown_design = encode_document({.nodes = {{.id = 1, .kind = Kind::markdown,
      .label = "Example Markdown", .value = "# Markdown heading", .action = {}}}, .next_id = 2});
  if (!problem_design || !markdown_design || write_design_file(problems_path, *problem_design) != PLAINROOT_CORE_FS_OK ||
      write_design_file(markdown_problem_path, *markdown_design) != PLAINROOT_CORE_FS_OK) return 1;

  for (const auto direction : {PLAINROOT_UI_TEXT_LTR, PLAINROOT_UI_TEXT_RTL}) {
    fixture::Context layout_context{
        plainroot::designer::create_context(direction == PLAINROOT_UI_TEXT_RTL ? "ar" : "en", direction),
        plainroot_ui_context_destroy};
    if (!layout_context) return 1;
    DesignerUi layout_ui(layout_context.get(), direction);
    if (!layout_ui.build()) return 1;
    layout_ui.open(path);
    for (const auto& [width, height] : {std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}}) {
      layout_ui.resize(width);
      if (!fixture::layout(layout_context.get(), width, height)) return 1;
      const plainroot_ui_widget* layout_root = nullptr;
      if (plainroot_ui_context_get_accessibility_root_v1(layout_context.get(), &layout_root) !=
          PLAINROOT_UI_RESULT_OK) return 1;
      if (!fixture::named(layout_root, "Search widgets") &&
          (!fixture::activate(layout_root, "Add widget", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT,
                              PLAINROOT_UI_WIDGET_BUTTON) ||
           !fixture::layout(layout_context.get(), width, height))) return 1;
      if (!fixture::named(layout_root, "Search widgets") || !fixture::named(layout_root, "Text and media") ||
          !fixture::named(layout_root, "Layout")) {
        std::cerr << "Palette categories must remain available at each window size and direction\n";
        return 1;
      }
      const auto* palette = fixture::named(layout_root, "Widget palette", PLAINROOT_UI_WIDGET_SCROLL_AREA);
      std::size_t described = 0;
      if (!palette_items_have_descriptions(palette, described) || described < 76) {
        std::cerr << "Each palette row must expose a description at every window size and direction\n";
        return 1;
      }
      if (width == 390 &&
          (!fixture::activate(layout_root, "Widgets", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT,
                              PLAINROOT_UI_WIDGET_BUTTON) ||
           !fixture::layout(layout_context.get(), width, height))) return 1;
      if (!select_workspace_view(layout_context.get(), layout_root, "Blueprint", width, height) ||
          !fixture::named(layout_root, "Widget size") ||
          !fixture::named(layout_root, "Rendered design") ||
          !select_workspace_view(layout_context.get(), layout_root, "Preview", width, height)) {
        std::cerr << "Blueprint must be reachable at each window size and direction\n";
        return 1;
      }
      if (width == 390 &&
          (!fixture::activate(layout_root, "Widgets", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT,
                              PLAINROOT_UI_WIDGET_BUTTON) ||
           !fixture::layout(layout_context.get(), width, height))) return 1;
    }
    if (!check_responsive_layout(layout_context.get(), layout_ui, responsive_path)) {
      std::cerr << "Responsive branch and hidden selection must follow the preview width at each window size\n";
      return 1;
    }
    if (!check_code_navigation(layout_context.get(), responsive)) {
      std::cerr << "Both generated targets must navigate between nested source ranges and Blueprint rows\n";
      return 1;
    }
    if (!check_problems(problems_path, markdown_problem_path, direction)) {
      std::cerr << "Problems must preserve drafts and return focus to the affected property at every reference size\n";
      return 1;
    }
    if (!check_split_workspace(responsive_path, responsive, direction)) {
      std::cerr << "Preview and Code must reflow together, preserving selection, focus, and property drafts\n";
      return 1;
    }
  }

  if (argc >= 3) {
    auto narrow_context = fixture::create_context();
    if (!narrow_context) return 1;
    DesignerUi narrow(narrow_context.get(), PLAINROOT_UI_TEXT_LTR);
    const plainroot_ui_widget* narrow_root = nullptr;
    if (!narrow.build()) return 1;
    narrow.open(argv[2]);
    narrow.resize(320);
    if (!fixture::layout(narrow_context.get(), 320, 420) ||
        plainroot_ui_context_get_accessibility_root_v1(narrow_context.get(), &narrow_root) != PLAINROOT_UI_RESULT_OK ||
        !select_workspace_view(narrow_context.get(), narrow_root, "Blueprint", 320, 420) ||
        !select_workspace_view(narrow_context.get(), narrow_root, "Code", 320, 420) ||
        !fixture::named(narrow_root, "Export…", PLAINROOT_UI_WIDGET_BUTTON)) {
      std::cerr << "All workspace modes must fit at the minimum window size\n";
      return 1;
    }
  }

  auto context = fixture::create_context();
  if (!context) return 1;
  DesignerUi ui(context.get(), PLAINROOT_UI_TEXT_LTR);
  if (!ui.build()) return 1;
  ui.open(path);
  if (!fixture::layout(context.get(), 1366, 768))
    return 1;
  const plainroot_ui_widget* root = nullptr;
  if (plainroot_ui_context_get_accessibility_root_v1(context.get(), &root) != PLAINROOT_UI_RESULT_OK)
    return 1;

  const auto act = [root, &context](std::string_view name, std::uint32_t role = 0) {
    if (fixture::activate(root, name, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT, role) &&
        fixture::layout(context.get(), 1366, 768))
      return true;
    std::cerr << "Could not activate " << name << '\n';
    return false;
  };
  const auto palette_named = [root](std::string_view name) {
    return fixture::named(fixture::named(root, "Widget palette", PLAINROOT_UI_WIDGET_SCROLL_AREA),
                          name, PLAINROOT_UI_WIDGET_LIST_BOX_OPTION);
  };
  const auto palette_act = [root, &context](std::string_view name) {
    const auto* palette = fixture::named(root, "Widget palette", PLAINROOT_UI_WIDGET_SCROLL_AREA);
    return fixture::activate(palette, name, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT,
                             PLAINROOT_UI_WIDGET_LIST_BOX_OPTION) &&
        fixture::layout(context.get(), 1366, 768);
  };
  const auto outline_named = [root, &context](std::string_view name) {
    if (!fixture::named(root, "Outline", PLAINROOT_UI_WIDGET_TREE)) {
      (void)fixture::activate(root, "Blueprint", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT,
                              PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION);
      (void)fixture::layout(context.get(), 1366, 768);
    }
    return fixture::named(fixture::named(root, "Outline", PLAINROOT_UI_WIDGET_TREE),
                          name, PLAINROOT_UI_WIDGET_TREE_ITEM);
  };
  const auto outline_act = [root, &context](std::string_view name) {
    if (!fixture::named(root, "Outline", PLAINROOT_UI_WIDGET_TREE)) {
      if (!fixture::activate(root, "Blueprint", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT,
                             PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION) ||
          !fixture::layout(context.get(), 1366, 768)) return false;
    }
    const auto* outline = fixture::named(root, "Outline", PLAINROOT_UI_WIDGET_TREE);
    return fixture::activate(outline, name, PLAINROOT_UI_ACCESSIBILITY_ACTION_SELECT,
                             PLAINROOT_UI_WIDGET_TREE_ITEM) &&
        fixture::layout(context.get(), 1366, 768);
  };
  const auto menu_command = [&act, &context](std::string_view name,
      std::initializer_list<std::uint32_t> keys) {
    if (!act(name, PLAINROOT_UI_WIDGET_BUTTON)) return false;
    for (const auto key : keys) {
      for (const std::uint32_t type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
        const plainroot_ui_event_v1 event{sizeof(event), type, key, 0, 0, 0};
        if (plainroot_ui_context_handle_event_v1(context.get(), &event) != PLAINROOT_UI_RESULT_OK ||
            !fixture::layout(context.get(), 1366, 768))
          return false;
      }
    }
    return true;
  };
  const auto save = [&menu_command] {
    return menu_command("File", {PLAINROOT_UI_KEY_HOME, PLAINROOT_UI_KEY_DOWN,
                                 PLAINROOT_UI_KEY_DOWN, PLAINROOT_UI_KEY_ENTER});
  };
  const auto undo = [&menu_command] {
    return menu_command("Edit", {PLAINROOT_UI_KEY_HOME, PLAINROOT_UI_KEY_ENTER});
  };
  const auto redo = [&menu_command] {
    return menu_command("Edit", {PLAINROOT_UI_KEY_HOME, PLAINROOT_UI_KEY_DOWN, PLAINROOT_UI_KEY_ENTER});
  };
  const auto duplicate = [&menu_command] {
    return menu_command("Edit", {PLAINROOT_UI_KEY_END, PLAINROOT_UI_KEY_UP,
                                 PLAINROOT_UI_KEY_UP, PLAINROOT_UI_KEY_ENTER});
  };
  const auto wrap = [&menu_command] {
    return menu_command("Edit", {PLAINROOT_UI_KEY_END, PLAINROOT_UI_KEY_UP, PLAINROOT_UI_KEY_ENTER});
  };
  const auto move = [&menu_command] {
    return menu_command("Edit", {PLAINROOT_UI_KEY_END, PLAINROOT_UI_KEY_ENTER});
  };
  const auto sheet = [&](std::string_view name) {
    return fixture::named(root, name, PLAINROOT_UI_WIDGET_CONTAINER);
  };
  const auto actions = [&] {
    return fixture::named(root, "Selected widget actions", PLAINROOT_UI_WIDGET_TOOLBAR);
  };
  const auto click_preview = [&](std::string_view name, float width = 1366, float height = 768) {
    const auto* widget = fixture::named(fixture::named(root, "Rendered design"),
                                       name, PLAINROOT_UI_WIDGET_CONTAINER);
    return widget && drag(context.get(), widget, widget, 0.5F, width, height);
  };
  const auto click_inspect = [&](float width = 1366, float height = 768) {
    const auto* inspect = fixture::named(actions(), "Inspect", PLAINROOT_UI_WIDGET_BUTTON);
    return inspect && drag(context.get(), inspect, inspect, 0.5F, width, height);
  };
  const auto* stage = fixture::named(root, "Preview viewport");
  const auto key = [&](std::uint32_t symbol, float width = 1366, float height = 768) {
    for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
      const plainroot_ui_event_v1 event{sizeof(event), static_cast<std::uint32_t>(type), symbol, 0, 0, 0};
      if (plainroot_ui_context_handle_event_v1(context.get(), &event) != PLAINROOT_UI_RESULT_OK ||
          !fixture::layout(context.get(), width, height)) return false;
    }
    return true;
  };
  const auto tab_to = [&](std::string_view name, std::uint32_t role, float width = 1366, float height = 768) {
    const auto* target = fixture::named(root, name, role);
    if (!target) return false;
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    for (int step = 0; step < 64; ++step) {
      if (plainroot_ui_widget_accessibility_v1(target, &info) != PLAINROOT_UI_RESULT_OK) return false;
      if (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) return true;
      if (!key(PLAINROOT_UI_KEY_TAB, width, height)) return false;
    }
    return false;
  };
  const auto* palette_search = fixture::named(root, "Search widgets", PLAINROOT_UI_WIDGET_TEXT_FIELD);
  plainroot_ui_accessibility_info_v1 add_info{};
  add_info.struct_size = sizeof(add_info);
  if (!palette_search || plainroot_ui_widget_accessibility_v1(
          fixture::named(root, "Add widget", PLAINROOT_UI_WIDGET_BUTTON), &add_info) != PLAINROOT_UI_RESULT_OK ||
      !(add_info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) || !key(PLAINROOT_UI_KEY_ENTER)) {
    std::cerr << "An opened empty design must focus Add widget and enter the palette on Enter\n";
    return 1;
  }
  if (!fixture::named(root, "Text and media") || !fixture::named(root, "Inputs") ||
      !fixture::named(root, "Navigation and menus") || !fixture::named(root, "Layout") ||
      plainroot_ui_context_insert_text_v1(context.get(), "image", 5) != PLAINROOT_UI_RESULT_OK ||
      !fixture::layout(context.get(), 1366, 768) ||
      !palette_named("Image") || fixture::named(root, "Inputs") ||
      !fixture::activate(fixture::named(root, "Widget palette", PLAINROOT_UI_WIDGET_SCROLL_AREA), "Image",
                         PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, PLAINROOT_UI_WIDGET_LIST_BOX_OPTION) ||
      !key(PLAINROOT_UI_KEY_DOWN) ||
      plainroot_ui_widget_accessibility_v1(palette_named("Image"), &add_info) != PLAINROOT_UI_RESULT_OK ||
      !(add_info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) ||
      !fixture::activate(root, "Search widgets", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS,
                         PLAINROOT_UI_WIDGET_TEXT_FIELD) ||
      !key(PLAINROOT_UI_KEY_SELECT_ALL) || !key(PLAINROOT_UI_KEY_BACKSPACE) ||
      plainroot_ui_context_insert_text_v1(context.get(), "layout", 6) != PLAINROOT_UI_RESULT_OK ||
      !fixture::layout(context.get(), 1366, 768) || !palette_named("Row") ||
      fixture::named(root, "Inputs") || !key(PLAINROOT_UI_KEY_SELECT_ALL) || !key(PLAINROOT_UI_KEY_BACKSPACE)) {
    std::cerr << "Palette categories and search must include all widget types: "
              << "image=" << bool(palette_named("Image")) << " row=" << bool(palette_named("Row"))
              << " inputs=" << bool(fixture::named(root, "Inputs")) << '\n';
    return 1;
  }
  if (plainroot_ui_context_insert_text_v1(context.get(), "LAB", 3) != PLAINROOT_UI_RESULT_OK ||
      !fixture::layout(context.get(), 1366, 768) || palette_named("Switch") ||
      !fixture::named(root, "Text and media") || fixture::named(root, "Inputs") ||
      !palette_named("Label") ||
      plainroot_ui_context_insert_text_v1(context.get(), "z", 1) != PLAINROOT_UI_RESULT_OK ||
      !fixture::layout(context.get(), 1366, 768) || !fixture::named(root, "No matching widgets.") ||
      !key(PLAINROOT_UI_KEY_BACKSPACE) || !key(PLAINROOT_UI_KEY_BACKSPACE) ||
      !key(PLAINROOT_UI_KEY_BACKSPACE) || !key(PLAINROOT_UI_KEY_BACKSPACE) ||
      !tab_to("Label", PLAINROOT_UI_WIDGET_LIST_BOX_OPTION) ||
      !key(PLAINROOT_UI_KEY_DOWN) ||
      plainroot_ui_widget_accessibility_v1(palette_named("Paragraph"), &add_info) != PLAINROOT_UI_RESULT_OK ||
      !(add_info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) ||
      !fixture::named(root, "Add widget", PLAINROOT_UI_WIDGET_BUTTON) ||
      !key(PLAINROOT_UI_KEY_UP) ||
      !key(PLAINROOT_UI_KEY_ENTER) || fixture::named(root, "Add widget", PLAINROOT_UI_WIDGET_BUTTON)) {
    std::cerr << "The empty canvas should lead to keyboard search and insertion\n";
    return 1;
  }
  if (!act("Blueprint", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION)) return 1;
  const auto* blueprint_widget = fixture::named(fixture::named(root, "Rendered design"), "Label",
                                                 PLAINROOT_UI_WIDGET_CONTAINER);
  const auto blueprint_bounds = widget_bounds(blueprint_widget);
  std::array<char, 80> expected_size{};
  std::snprintf(expected_size.data(), expected_size.size(), "%.0f × %.0f px",
                blueprint_bounds.width, blueprint_bounds.height);
  std::unique_ptr<plainroot_render_command_list_v2, decltype(&plainroot_render_command_list_v2_destroy)>
      blueprint_commands(plainroot_render_command_list_v2_create(), plainroot_render_command_list_v2_destroy);
  bool measurement_found = false;
  if (!blueprint_commands || blueprint_bounds.width <= 0 || blueprint_bounds.height <= 0 ||
      plainroot_ui_context_emit_v1(context.get(), blueprint_commands.get()) != PLAINROOT_UI_RESULT_OK) return 1;
  for (std::size_t index = 0; index < plainroot_render_command_list_v2_count(blueprint_commands.get()); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    command.base.struct_size = sizeof(command.base);
    if (!plainroot_render_command_list_v2_get(blueprint_commands.get(), index, &command)) return 1;
    if (command.layout) {
      const char* text = plainroot_render_text_layout_utf8(command.layout, nullptr);
      measurement_found |= text && std::string_view(text) == expected_size.data();
    }
  }
  plainroot_ui_accessibility_info_v1 size_info{};
  size_info.struct_size = sizeof(size_info);
  const auto* size_widget = fixture::named(root, "Widget size", PLAINROOT_UI_WIDGET_CONTAINER);
  if (!measurement_found ||
      plainroot_ui_widget_accessibility_v1(size_widget, &size_info) != PLAINROOT_UI_RESULT_OK ||
      !size_info.description_utf8 || std::string_view(size_info.description_utf8, size_info.description_length) !=
          expected_size.data() || fixture::named(fixture::named(root, "Widget panel"), "Outline")) {
    std::cerr << "Blueprint must display live widget measurements outside the widget panel\n";
    return 1;
  }
  const auto* added_row = outline_named("Label");
  plainroot_ui_accessibility_info_v1 added_info{};
  added_info.struct_size = sizeof(added_info);
  if (!fixture::activate(fixture::named(root, "Outline", PLAINROOT_UI_WIDGET_TREE), "Label",
                         PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, PLAINROOT_UI_WIDGET_TREE_ITEM) ||
      plainroot_ui_widget_accessibility_v1(added_row, &added_info) != PLAINROOT_UI_RESULT_OK ||
      !(added_info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) || !key(PLAINROOT_UI_KEY_ENTER) ||
      !sheet("Properties") || !key(PLAINROOT_UI_KEY_ESCAPE) || sheet("Properties") ||
      !act("Preview", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION)) {
    std::cerr << "Keyboard insertion must focus the new outline entry and open its inspector on Enter\n";
    return 1;
  }
  const auto canvas_before = widget_bounds(stage);
  if (!act("View settings", PLAINROOT_UI_WIDGET_BUTTON) ||
      !sheet("View settings") ||
      !act("Widget outlines", PLAINROOT_UI_WIDGET_CHIP) ||
      widget_bounds(stage).width != canvas_before.width ||
      !click_preview("Label") || !actions() || sheet("Properties")) {
    std::cerr << "Settings should use a nonmodal sheet and leave Preview selection available\n";
    return 1;
  }
  const auto canvas_after = widget_bounds(stage);
  const auto floating = widget_bounds(actions());
  if (canvas_before.x != canvas_after.x || canvas_before.y != canvas_after.y ||
      canvas_before.width != canvas_after.width || canvas_before.height != canvas_after.height ||
      floating.y <= canvas_after.y ||
      floating.y + floating.height >= canvas_after.y + canvas_after.height) {
    std::cerr << "Selection should float its actions within the existing preview bounds\n";
    return 1;
  }
  if (!click_inspect() ||
      !sheet("Properties") || sheet("View settings") ||
      fixture::named(root, "Widget outlines", PLAINROOT_UI_WIDGET_CHIP)) {
    std::cerr << "Inspect should be clickable above the sheet and switch it to properties\n";
    return 1;
  }
  const auto* caption = fixture::named(root, "Widget label", PLAINROOT_UI_WIDGET_TEXT_FIELD);
  if (!caption || plainroot_ui_widget_set_text_v1(const_cast<plainroot_ui_widget*>(caption),
      "Appearance", 10) != PLAINROOT_UI_RESULT_OK)
    return 1;
  if (!act("Apply properties") || !act("Close side sheet") || sheet("Properties") ||
      !undo() || !redo() || !act("Text field") ||
      !act("Switch") || !act("Button") || !act("Markdown") ||
      !act("File", PLAINROOT_UI_WIDGET_BUTTON))
    return 1;
  // The popup opens below File. Save follows two 48-unit actions and the
  // separator. Click inside that row so palette reflow cannot move the target.
  const auto file = visual_bounds(fixture::named(root, "File", PLAINROOT_UI_WIDGET_BUTTON));
  const float save_x = file.x + file.width / 2;
  const float save_y = file.y + file.height + 136;
  for (const auto type : {PLAINROOT_UI_EVENT_POINTER_DOWN, PLAINROOT_UI_EVENT_POINTER_UP}) {
    const plainroot_ui_event_v1 event{sizeof(event), static_cast<std::uint32_t>(type), 0, 0, save_x, save_y};
    if (plainroot_ui_context_handle_event_v1(context.get(), &event) != PLAINROOT_UI_RESULT_OK ||
        !fixture::layout(context.get(), 1366, 768)) return 1;
  }

  const auto saved = read_design_file(path);
  const auto design = saved ? decode_document(*saved) : std::nullopt;
  if (!design || design->nodes.size() != 5 || design->nodes.front().label != "Appearance" ||
      design->nodes.back().kind != Kind::markdown) {
    std::cerr << "The authored form did not save its controls and properties\n";
    return 1;
  }
  ui.open(path);
  if (!fixture::layout(context.get(), 1366, 768)) return 1;
  const auto* viewport = fixture::named(root, "Rendered design");
#ifndef DESIGNER_WITH_MARKDOWN
  if (!fixture::named(viewport, "Markdown preview is unavailable.") ||
      !fixture::named(viewport, "plainroot-ui-mdviewer")) {
    std::cerr << "The preview must identify a missing Markdown viewer\n";
    return 1;
  }
#endif
  const auto portrait = widget_bounds(viewport);
  if (portrait.width != 390 || portrait.height != 844 ||
      !act("Rotate viewport", PLAINROOT_UI_WIDGET_BUTTON))
    return 1;
  const auto landscape = widget_bounds(viewport);
  const auto* preview_button = fixture::named(root, "Apply", PLAINROOT_UI_WIDGET_BUTTON);
  if (landscape.width != 844 || landscape.height != 390 || !preview_button ||
      fixture::activate(root, "Apply", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT,
                        PLAINROOT_UI_WIDGET_BUTTON)) {
    std::cerr << "The preview must use exact dimensions and leave designed controls inert\n";
    return 1;
  }
  if (!menu_command("Viewport size", {PLAINROOT_UI_KEY_HOME, PLAINROOT_UI_KEY_DOWN,
                                       PLAINROOT_UI_KEY_DOWN, PLAINROOT_UI_KEY_ENTER}) ||
      widget_bounds(viewport).width != 1366 || widget_bounds(viewport).height != 768 ||
      !menu_command("Viewport size", {PLAINROOT_UI_KEY_END, PLAINROOT_UI_KEY_ENTER}))
    return 1;
  const auto set_dimension = [root](std::string_view caption, const char* value) {
    const auto* input = fixture::named(root, caption, PLAINROOT_UI_WIDGET_TEXT_FIELD);
    return input && plainroot_ui_widget_set_text_v1(const_cast<plainroot_ui_widget*>(input),
        value, 3) == PLAINROOT_UI_RESULT_OK;
  };
  if (!set_dimension("Width", "600") || !set_dimension("Height", "400") || !act("Resize") ||
      widget_bounds(viewport).width != 600 || widget_bounds(viewport).height != 400 ||
      fixture::named(root, "Width", PLAINROOT_UI_WIDGET_TEXT_FIELD) ||
      !fixture::named(root, "600 × 400", PLAINROOT_UI_WIDGET_LABEL)) {
    std::cerr << "Custom viewport dimensions did not reach the preview page\n";
    return 1;
  }
  if (!menu_command("Zoom", {PLAINROOT_UI_KEY_HOME, PLAINROOT_UI_KEY_DOWN,
                               PLAINROOT_UI_KEY_DOWN, PLAINROOT_UI_KEY_ENTER}) ||
      visual_bounds(viewport).width != 300 || visual_bounds(viewport).height != 200 ||
      widget_bounds(viewport).width != 600 || widget_bounds(viewport).height != 400 ||
      !fixture::named(root, "600 × 400", PLAINROOT_UI_WIDGET_LABEL)) {
    std::cerr << "Zoom should scale the preview without changing its logical size\n";
    return 1;
  }
  const auto* toolbar = fixture::named(root, "Workspace toolbar", PLAINROOT_UI_WIDGET_TOOLBAR);
  const auto* widgets_toggle = fixture::named(toolbar, "Widgets", PLAINROOT_UI_WIDGET_BUTTON);
  const auto toggle_inside_toolbar = [&] {
    const auto bar = widget_bounds(toolbar);
    const auto widgets = widget_bounds(widgets_toggle);
    return widgets.width >= 40 && widgets.x >= bar.x &&
        widgets.x + widgets.width <= bar.x + bar.width &&
        widgets.y >= bar.y && widgets.y + widgets.height <= bar.y + bar.height;
  };
  const auto panel_fills_workspace = [&] {
    const auto panel = widget_bounds(fixture::named(root, "Widget panel"));
    const auto bar = widget_bounds(toolbar);
    const auto body = widget_bounds(stage);
    return panel.height > bar.height && panel.y == bar.y &&
        panel.y + panel.height == body.y + body.height && panel.x + panel.width <= bar.x &&
        bar.x == body.x && bar.width == body.width;
  };
  if (!toggle_inside_toolbar() || !panel_fills_workspace()) {
    std::cerr << "The Widgets toggle should be in the toolbar beside the full-height panel\n";
    return 1;
  }
  const auto* preview_mode = fixture::named(toolbar, "Preview", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION);
  const auto* code_mode = fixture::named(toolbar, "Code", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION);
  const auto code_edge = widget_bounds(code_mode);
  const auto toolbar_edge = widget_bounds(toolbar);
  const plainroot_ui_event_v1 left{sizeof(left), PLAINROOT_UI_EVENT_KEY_DOWN,
                                   PLAINROOT_UI_KEY_LEFT, 0, 0, 0};
  if (!preview_mode || !code_mode ||
      code_edge.x + code_edge.width < toolbar_edge.x + toolbar_edge.width - 16) {
    std::cerr << "The view selector should be at the end of the workspace toolbar\n";
    return 1;
  }
  if (!drag(context.get(), code_mode, code_mode, 0.5F)) return 1;
  const auto* export_action = fixture::named(
      toolbar, "Export…", PLAINROOT_UI_WIDGET_BUTTON);
  const auto* language = fixture::named(toolbar, "Code language", PLAINROOT_UI_WIDGET_BUTTON_GROUP);
  const auto* lua = fixture::named(language, "Lua", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION);
  if (!export_action || widget_bounds(export_action).height <= 0 ||
      !fixture::named(language, "C++", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION) ||
      !lua || !act("Lua", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION) ||
      widget_bounds(viewport).width != 600 || visual_bounds(viewport).width != 300 ||
      !fixture::named(toolbar, "Viewport size", PLAINROOT_UI_WIDGET_BUTTON)) {
    std::cerr << "Wide Code should expose language, export, and viewport controls while preserving preview zoom\n";
    return 1;
  }
  if (!fixture::activate(root, "Code", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS,
                         PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION) ||
      plainroot_ui_context_handle_event_v1(context.get(), &left) != PLAINROOT_UI_RESULT_OK ||
      !fixture::layout(context.get(), 1366, 768) ||
      !fixture::named(root, "Rendered design") || widget_bounds(viewport).width != 600 ||
      visual_bounds(viewport).width != 300 ||
      fixture::named(toolbar, "Export…", PLAINROOT_UI_WIDGET_BUTTON) ||
      fixture::named(toolbar, "Code language", PLAINROOT_UI_WIDGET_BUTTON_GROUP)) {
    std::cerr << "Keyboard switching should return to Preview and preserve the viewport\n";
    return 1;
  }
  const auto* first = outline_named("Appearance");
  const auto* second = outline_named("Text field");
  if (!drag(context.get(), second, first, 0.25F, 1366, 768, "Drop before Appearance.") ||
      !save()) return 1;
  auto reordered = read_design_file(path);
  auto moved = reordered ? decode_document(*reordered) : std::nullopt;
  if (!moved || moved->nodes[0].id != design->nodes[1].id ||
      moved->nodes[1].id != design->nodes[0].id || !undo()) {
    std::cerr << "Dragging an outline row must reorder the existing nodes\n";
    return 1;
  }
  first = outline_named("Appearance");
  auto* palette = const_cast<plainroot_ui_widget*>(
      fixture::named(root, "Widget palette", PLAINROOT_UI_WIDGET_SCROLL_AREA));
  if (plainroot_ui_scroll_area_set_offset_v1(palette, 0, 0) != PLAINROOT_UI_RESULT_OK ||
      !fixture::layout(context.get(), 1366, 768)) return 1;
  const auto* palette_item = palette_named("Label");
  if (!drag(context.get(), palette_item, first, 0.25F) || !save()) return 1;
  reordered = read_design_file(path);
  moved = reordered ? decode_document(*reordered) : std::nullopt;
  if (!moved || moved->nodes.size() != 6 || moved->nodes[0].label != "Label" ||
      moved->nodes[1].id != design->nodes[0].id) {
    std::cerr << "Dragging from the palette must insert one new node at the drop position\n";
    return 1;
  }
  const auto* preview_label = fixture::named(viewport, "Label", PLAINROOT_UI_WIDGET_CONTAINER);
  const auto* preview_appearance = fixture::named(viewport, "Appearance", PLAINROOT_UI_WIDGET_CONTAINER);
  if (!drag(context.get(), preview_appearance, preview_label, 0.25F) || !save()) return 1;
  reordered = read_design_file(path);
  moved = reordered ? decode_document(*reordered) : std::nullopt;
  if (!moved || moved->nodes[0].id != design->nodes[0].id || moved->nodes[1].label != "Label") {
    std::cerr << "Dragging a widget on the preview must reorder the same document\n";
    return 1;
  }
  if (!click_preview("Appearance") || !actions() || sheet("Properties") ||
      !act("Inspect") || !sheet("Properties")) {
    std::cerr << "Preview selection at 50 percent should reveal actions and allow inspection\n";
    return 1;
  }
  const auto* draft = fixture::named(root, "Widget label", PLAINROOT_UI_WIDGET_TEXT_FIELD);
  const plainroot_ui_event_v1 escape{sizeof(escape), PLAINROOT_UI_EVENT_KEY_DOWN,
                                     PLAINROOT_UI_KEY_ESCAPE, 0, 0, 0};
  if (!draft || plainroot_ui_widget_set_text_v1(const_cast<plainroot_ui_widget*>(draft),
      "Pending edit", 12) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_context_handle_event_v1(context.get(), &escape) != PLAINROOT_UI_RESULT_OK ||
      !fixture::layout(context.get(), 1366, 768) || sheet("Properties") ||
      !click_preview("Appearance") || !act("Inspect") || !sheet("Properties")) {
    std::cerr << "Escape should close the sheet and selecting the same widget should allow inspecting again\n";
    return 1;
  }
  const char* draft_text = nullptr;
  std::uint32_t draft_size = 0;
  if (plainroot_ui_text_field_get_text_v1(draft, &draft_text, &draft_size) != PLAINROOT_UI_RESULT_OK ||
      !draft_text || std::string_view(draft_text, draft_size) != "Pending edit") {
    std::cerr << "Reopening the sheet for the same widget should preserve its unsubmitted fields\n";
    return 1;
  }
  const auto draft_is = [&](std::string_view expected) {
    return plainroot_ui_text_field_get_text_v1(draft, &draft_text, &draft_size) == PLAINROOT_UI_RESULT_OK &&
        draft_text && std::string_view(draft_text, draft_size) == expected;
  };
  if (!act("Code", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION) || sheet("Properties") ||
      !outline_act("Label") || !sheet("Properties") || !draft_is("Pending edit") ||
      !fixture::named(root, "Apply or discard the property edits to continue.") ||
      !save() || read_design_file(path) != reordered || !draft_is("Pending edit")) {
    std::cerr << "A property draft must survive Code, a selection attempt, and an attempted save\n";
    return 1;
  }
  for (const auto& [width, height] : {std::pair{768, 1024}, std::pair{390, 844}, std::pair{1366, 768}}) {
    ui.resize(width);
    if (!fixture::layout(context.get(), width, height) || !sheet("Properties") || !draft_is("Pending edit")) {
      std::cerr << "The current property draft must survive crossing a workspace breakpoint\n";
      return 1;
    }
  }
  if (!act("Discard property edits") || !draft_is("Appearance") || read_design_file(path) != reordered ||
      !act("Preview", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION) ||
      !act("Close side sheet") || !click_preview("Appearance") || !act("Inspect")) {
    std::cerr << "Discarding explicitly must restore the applied fields without a document edit\n";
    return 1;
  }
  if (!act("Delete widget", PLAINROOT_UI_WIDGET_BUTTON) || actions() || sheet("Properties") ||
      fixture::named(viewport, "Appearance", PLAINROOT_UI_WIDGET_CONTAINER) || !undo() ||
      !fixture::named(viewport, "Appearance", PLAINROOT_UI_WIDGET_CONTAINER)) {
    std::cerr << "The component toolbar should delete the selected widget as one undoable edit\n";
    return 1;
  }
  if (write_design_file(path, *empty) != PLAINROOT_CORE_FS_OK || !save() ||
      read_design_file(path) != empty) {
    std::cerr << "Saving over an externally changed design was not rejected\n";
    return 1;
  }
  const auto start = [&] { return fixture::named(root, "Widget panel") != nullptr; };
  const auto canvas = [&] { return fixture::named(root, "Rendered design") != nullptr; };
  if (!start() || !drag(context.get(), widgets_toggle, widgets_toggle, 0.5F) || start() ||
      widget_bounds(toolbar).width <= toolbar_edge.width || !toggle_inside_toolbar() ||
      widget_bounds(stage).width <= canvas_before.width || widget_bounds(viewport).width != 600) {
    std::cerr << "Collapsing Widgets should widen the toolbar and canvas and preserve the viewport\n";
    return 1;
  }
  ui.resize(390);
  const auto toggle = [root, &context](std::string_view name, float width, float height) {
    return fixture::activate(root, name, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT,
                             PLAINROOT_UI_WIDGET_BUTTON) && fixture::layout(context.get(), width, height);
  };
  plainroot_ui_accessibility_info_v1 lua_info{};
  lua_info.struct_size = sizeof(lua_info);
  if (!fixture::layout(context.get(), 390, 844) ||
      !select_workspace_view(context.get(), root, "Preview", 390, 844) ||
      !tab_to("Workspace view", PLAINROOT_UI_WIDGET_DROPDOWN, 390, 844) ||
      !key(PLAINROOT_UI_KEY_ENTER, 390, 844) ||
      !key(PLAINROOT_UI_KEY_DOWN, 390, 844) ||
      !key(PLAINROOT_UI_KEY_DOWN, 390, 844) ||
      !key(PLAINROOT_UI_KEY_ENTER, 390, 844) ||
      !tab_to("Export…", PLAINROOT_UI_WIDGET_BUTTON, 390, 844) ||
      !fixture::named(toolbar, "Export…", PLAINROOT_UI_WIDGET_BUTTON) ||
      plainroot_ui_widget_accessibility_v1(lua, &lua_info) != PLAINROOT_UI_RESULT_OK ||
      !(lua_info.state & PLAINROOT_UI_WIDGET_STATE_SELECTED) ||
      !select_workspace_view(context.get(), root, "Preview", 390, 844)) {
    std::cerr << "The narrow Code toolbar should keep its controls and remember the language\n";
    return 1;
  }
  const auto compact_toolbar = widget_bounds(toolbar);
  const auto compact_canvas = widget_bounds(stage);
  if (!canvas() || start() ||
      !click_preview("Appearance", 390, 844) || !actions() ||
      !toggle("View settings", 390, 844) || !sheet("View settings") || !canvas() ||
      !click_inspect(390, 844) || !sheet("Properties") ||
      !toggle("Widgets", 390, 844) || !start() || canvas() || sheet("Properties")) {
    std::cerr << "Widgets should replace the canvas and dismiss its sheet at phone width\n";
    return 1;
  }
  const auto compact_panel = widget_bounds(fixture::named(root, "Widget panel"));
  if (compact_panel.y != compact_toolbar.y ||
      compact_panel.y + compact_panel.height != compact_canvas.y + compact_canvas.height ||
      !toggle_inside_toolbar() || widget_bounds(toolbar).width >= compact_toolbar.width ||
      fixture::named(toolbar, "Workspace view", PLAINROOT_UI_WIDGET_DROPDOWN) ||
      fixture::named(toolbar, "Zoom", PLAINROOT_UI_WIDGET_BUTTON) ||
      !drag(context.get(), widgets_toggle, widgets_toggle, 0.5F, 390, 844) || !canvas() || start() ||
      widget_bounds(viewport).width != 600) {
    std::cerr << "The full-height phone panel should leave a compact toolbar for returning to the canvas\n";
    return 1;
  }
  if (compact_toolbar.height > 120 || !toggle_inside_toolbar() ||
      !fixture::named(toolbar, "Zoom", PLAINROOT_UI_WIDGET_BUTTON)) {
    std::cerr << "The workspace toolbar should keep Zoom reachable at phone width\n";
    return 1;
  }
  ui.resize(768);
  if (!fixture::layout(context.get(), 768, 1024)) return 1;
  const auto tablet_toolbar = widget_bounds(toolbar);
  if (!toggle("Widgets", 768, 1024) || !start() || !canvas() || !panel_fills_workspace() ||
      !toggle_inside_toolbar() || widget_bounds(toolbar).width >= tablet_toolbar.width) {
    std::cerr << "The tablet layout should keep the canvas alongside Widgets\n";
    return 1;
  }
  ui.resize(1366);
  if (!fixture::layout(context.get(), 1366, 768) || start() || !canvas()) {
    std::cerr << "Desktop collapse preferences should survive resizing the window\n";
    return 1;
  }
  if (!menu_command("File", {PLAINROOT_UI_KEY_END, PLAINROOT_UI_KEY_UP, PLAINROOT_UI_KEY_ENTER}) ||
      !fixture::named(root, "From concept to reality.") || canvas() ||
      fixture::named(root, "Workspace toolbar", PLAINROOT_UI_WIDGET_TOOLBAR) ||
      !menu_command("File", {PLAINROOT_UI_KEY_HOME, PLAINROOT_UI_KEY_ENTER}) ||
      fixture::named(root, "From concept to reality.") || !fixture::named(root, "Untitled design")) {
    std::cerr << "File > Close should leave Designer open, and File > New should restore authoring\n";
    return 1;
  }
  const auto settings_bytes = argc == 3 ? read_design_file(argv[2]) : std::nullopt;
  const auto settings = settings_bytes ? decode_document(*settings_bytes) : std::nullopt;
  const auto example = settings ? generate_views(*settings) : std::nullopt;
  if (!example || !menu_command("File", {PLAINROOT_UI_KEY_HOME, PLAINROOT_UI_KEY_DOWN, PLAINROOT_UI_KEY_DOWN,
          PLAINROOT_UI_KEY_DOWN, PLAINROOT_UI_KEY_DOWN, PLAINROOT_UI_KEY_ENTER}) ||
      !fixture::named(root, "Untitled design") || !fixture::named(root, "Appearance", PLAINROOT_UI_WIDGET_LABEL) ||
      !fixture::named(root, "Display name", PLAINROOT_UI_WIDGET_TEXT_FIELD) ||
      !fixture::named(root, "Dark theme", PLAINROOT_UI_WIDGET_SWITCH) ||
      !act("Code", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION) || !act("C++", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION)) {
    std::cerr << "File must open the Settings example as an untitled form\n";
    return 1;
  }
  const auto example_code = [&] {
    return const_cast<plainroot_ui_widget*>(fixture::named(root, "Generated code", PLAINROOT_UI_WIDGET_SCROLL_AREA));
  };
  if (!check_highlighted_source(context.get(), example_code(), example->cpp, 1366, 768) ||
      !act("Lua", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION) ||
      !check_highlighted_source(context.get(), example_code(), example->lua, 1366, 768) ||
      !act("Preview", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION) ||
      read_design_file(argv[2]) != settings_bytes) {
    std::cerr << "The example must generate the same code as the original Settings fixture\n";
    return 1;
  }
  const auto blueprint_text = [&](std::string_view expected, const plainroot_ui_widget* inside = nullptr) {
    using Commands = std::unique_ptr<plainroot_render_command_list_v2, decltype(&plainroot_render_command_list_v2_destroy)>;
    Commands commands(plainroot_render_command_list_v2_create(), plainroot_render_command_list_v2_destroy);
    if (!commands || !fixture::layout(context.get(), 1366, 768) ||
        plainroot_ui_context_emit_v1(context.get(), commands.get()) != PLAINROOT_UI_RESULT_OK)
      return false;
    const auto viewport = visual_bounds(inside ? inside : fixture::named(root, "Preview viewport"));
    for (std::size_t index = 0; index < plainroot_render_command_list_v2_count(commands.get()); ++index) {
      plainroot_render_command_v2 command{};
      command.struct_size = sizeof(command);
      command.base.struct_size = sizeof(command.base);
      if (!plainroot_render_command_list_v2_get(commands.get(), index, &command)) return false;
      if (inside && (command.base.x < viewport.x || command.base.x >= viewport.x + viewport.width)) continue;
      if (command.base.y < viewport.y || command.base.y >= viewport.y + viewport.height) continue;
      if (expected.empty() && command.base.type == PLAINROOT_RENDER_COMMAND_RECTANGLE &&
          command.base.color[0] == 0.54F && command.base.color[1] == command.base.color[0] &&
          command.base.color[2] == command.base.color[0] && command.base.width > command.base.height &&
          command.base.x + command.base.width <= viewport.x + viewport.width &&
          command.base.y + command.base.height <= viewport.y + viewport.height) return true;
      if (!command.layout) continue;
      const char* text = plainroot_render_text_layout_utf8(command.layout, nullptr);
      if (text && expected == text) return true;
    }
    return false;
  };
  const auto* rendered_settings = fixture::named(root, "Rendered design");
  const auto* appearance = fixture::named(rendered_settings, "Appearance", PLAINROOT_UI_WIDGET_CONTAINER);
  if (!blueprint_text("Appearance") || !act("Blueprint", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION) || !appearance) {
    std::cerr << "The Settings example must expose its label and open in Blueprint\n";
    return 1;
  }
  const auto appearance_bounds = widget_bounds(appearance);
  std::array<char, 80> appearance_size{};
  std::snprintf(appearance_size.data(), appearance_size.size(), "%.0f × %.0f px",
                appearance_bounds.width, appearance_bounds.height);
  if (!blueprint_text("12 px") || !blueprint_text(appearance_size.data(), appearance) ||
      !blueprint_text("", appearance) || blueprint_text("Appearance") ||
      !act("Preview", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION) || !blueprint_text("Appearance")) {
    std::cerr << "Blueprint must show the widget size, text wireframe, and measured gap with Preview paint hidden\n";
    return 1;
  }
  const auto nested_path = (temporary.path / "nested.json").string();
  if (write_design_file(nested_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(nested_path);
  if (!fixture::layout(context.get(), 1366, 768) ||
      !act("Add widget", PLAINROOT_UI_WIDGET_BUTTON) ||
      !palette_act("Row") || !palette_act("Label") ||
      !palette_act("Switch") || !click_preview("Label") || !save()) {
    std::cerr << "The palette must insert relative to a selected layout or widget\n";
    return 1;
  }
  const auto nested_bytes = read_design_file(nested_path);
  const auto nested = nested_bytes ? decode_document(*nested_bytes) : std::nullopt;
  if (!nested || nested->nodes.size() != 3 || nested->nodes.front().kind != Kind::row ||
      children_of(*nested, nested->nodes.front().id).size() != 2) {
    std::cerr << "The saved row must contain its two authored children\n";
    return 1;
  }
  if (!outline_act("Row") || !act("Inspect selection") ||
      !fixture::named(root, "Spacing", PLAINROOT_UI_WIDGET_TEXT_FIELD) ||
      !set_dimension("Spacing", "257") || !act("Apply properties") ||
      !fixture::named(root, "Enter a whole number from 0 to 256.") ||
      !set_dimension("Spacing", "024") || !act("Apply properties") || !save()) {
    std::cerr << "The layout inspector must reject invalid spacing before applying a valid change\n";
    return 1;
  }
  const auto updated_bytes = read_design_file(nested_path);
  const auto updated = updated_bytes ? decode_document(*updated_bytes) : std::nullopt;
  if (!updated || updated->nodes.front().spacing != 24 ||
      !act("Blueprint", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION) || !blueprint_text("24 px") || !undo() || !save()) {
    std::cerr << "Blueprint must measure the updated gap between widgets in a row\n";
    return 1;
  }
  const auto undo_bytes = read_design_file(nested_path);
  if (!undo_bytes || decode_document(*undo_bytes) != nested) return 1;

  const auto content_path = (temporary.path / "content.json").string();
  if (write_design_file(content_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(content_path);
  const auto set_property = [root](std::string_view name, std::uint32_t role, std::string_view text) {
    const auto* field = fixture::named(root, name, role);
    return field && plainroot_ui_widget_set_text_v1(const_cast<plainroot_ui_widget*>(field),
        text.data(), static_cast<std::uint32_t>(text.size())) == PLAINROOT_UI_RESULT_OK;
  };
  if (!fixture::layout(context.get(), 1366, 768) ||
      !palette_act("Text area") || !act("Inspect selection") ||
      !set_property("Text", PLAINROOT_UI_WIDGET_TEXT_AREA, "A\né") ||
      !set_property("Maximum text bytes", PLAINROOT_UI_WIDGET_TEXT_FIELD, "3") ||
      !act("Apply properties") || !fixture::named(root, "The text exceeds the byte limit.") ||
      !set_property("Maximum text bytes", PLAINROOT_UI_WIDGET_TEXT_FIELD, "4") ||
      !set_property("Visible lines", PLAINROOT_UI_WIDGET_TEXT_FIELD, "5") ||
      !set_property("Placeholder", PLAINROOT_UI_WIDGET_TEXT_FIELD, "Add notes") ||
      !act("Apply properties") || !act("Close side sheet") ||
      !palette_act("Paragraph") || !act("Inspect selection") ||
      !set_property("Text", PLAINROOT_UI_WIDGET_TEXT_AREA, "First line\tSecond line") ||
      !act("Apply properties") || !fixture::named(root, "Use spaces and line breaks in paragraph text.") ||
      !set_property("Text", PLAINROOT_UI_WIDGET_TEXT_AREA, "First line\nSecond line") ||
      !act("Apply properties") || !act("Close side sheet") ||
      !palette_act("Code block") || !act("Inspect selection") ||
      !set_property("Text", PLAINROOT_UI_WIDGET_TEXT_AREA, "\treturn 0;") ||
      !act("Apply properties") || !fixture::named(root, "Enter source code using spaces and line breaks.") ||
      !set_property("Text", PLAINROOT_UI_WIDGET_TEXT_AREA, "int main() {\n    return 0;\n}") ||
      !set_property("Visible lines", PLAINROOT_UI_WIDGET_TEXT_FIELD, "2") ||
      !set_property("Scroll viewport width", PLAINROOT_UI_WIDGET_TEXT_FIELD, "260") ||
      !act("Apply properties") || !act("Close side sheet") || !save()) {
    std::cerr << "Authoring multiline content must retain valid text and show byte-limit errors\n";
    return 1;
  }
  const auto content_bytes = read_design_file(content_path);
  const auto content = content_bytes ? decode_document(*content_bytes) : std::nullopt;
  if (!content || content->nodes.size() != 3 || content->nodes[0].kind != Kind::text_area ||
      content->nodes[0].value != "A\né" || content->nodes[0].max_bytes != 4 ||
      content->nodes[0].visible_lines != 5 || content->nodes[0].placeholder != "Add notes" ||
      content->nodes[1].kind != Kind::paragraph || content->nodes[1].value != "First line\nSecond line" ||
      content->nodes[2].kind != Kind::code_block || content->nodes[2].value != "int main() {\n    return 0;\n}" ||
      content->nodes[2].visible_lines != 2 || content->nodes[2].viewport_width != 260) {
    std::cerr << "Saving must preserve authored content and input properties\n";
    return 1;
  }
  ui.open(content_path);
  if (!fixture::layout(context.get(), 1366, 768) ||
      !fixture::named(root, "First line\nSecond line", PLAINROOT_UI_WIDGET_RICH_TEXT) ||
      !fixture::named(root, "int main() {\n    return 0;\n}", PLAINROOT_UI_WIDGET_RICH_TEXT) ||
      !fixture::named(root, "Text area", PLAINROOT_UI_WIDGET_TEXT_AREA))
    return 1;

  const auto progress_path = (temporary.path / "progress.json").string();
  if (write_design_file(progress_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(progress_path);
  if (!fixture::layout(context.get(), 1366, 768) || !palette_act("Progress indicator") ||
      !act("Inspect selection") || !set_property("Initial percentage", PLAINROOT_UI_WIDGET_TEXT_FIELD, "101") ||
      !act("Apply properties") || !fixture::named(root, "Enter a whole number from 0 to 100.") ||
      !set_property("Initial percentage", PLAINROOT_UI_WIDGET_TEXT_FIELD, "45") ||
      !set_property("Progress binding", PLAINROOT_UI_WIDGET_TEXT_FIELD, "refresh") ||
      !act("Initially indeterminate", PLAINROOT_UI_WIDGET_SWITCH)) {
    std::cerr << "Progress properties must validate percentages and allow indeterminate state\n";
    return 1;
  }
  auto* shape = const_cast<plainroot_ui_widget*>(fixture::named(root, "Progress shape", PLAINROOT_UI_WIDGET_DROPDOWN));
  if (!shape || plainroot_ui_dropdown_set_value_v1(shape, 2) != PLAINROOT_UI_RESULT_OK ||
      !act("Apply properties") || !act("Close side sheet") || !save()) return 1;
  const auto progress_bytes = read_design_file(progress_path);
  const auto progress = progress_bytes ? decode_document(*progress_bytes) : std::nullopt;
  if (!progress || progress->nodes.size() != 1 || progress->nodes[0].kind != Kind::progress_indicator ||
      progress->nodes[0].progress_percent != 45 || progress->nodes[0].progress_key != "refresh" ||
      progress->nodes[0].appearance != "circular" || !progress->nodes[0].indeterminate) return 1;
  ui.open(progress_path);
  if (!fixture::layout(context.get(), 1366, 768) ||
      !fixture::named(root, "Progress indicator", PLAINROOT_UI_WIDGET_PROGRESS_INDICATOR)) return 1;

  const auto attachments_path = (temporary.path / "attachments.json").string();
  if (write_design_file(attachments_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(attachments_path);
  if (!fixture::layout(context.get(), 1366, 768) || !palette_act("Button") ||
      !act("Inspect selection") ||
      !set_property("Tooltip details", PLAINROOT_UI_WIDGET_TEXT_AREA, "Reports include notes.") ||
      !act("Apply properties") || !fixture::named(root, "Enter a single line of tooltip text or a title.") ||
      !set_property("Tooltip text or title", PLAINROOT_UI_WIDGET_TEXT_FIELD, "Review the report") ||
      !set_property("Badge label", PLAINROOT_UI_WIDGET_TEXT_FIELD, "3") ||
      !act("Apply properties") || !fixture::named(root, "Describe the status indicated by this badge.") ||
      !set_property("Badge description", PLAINROOT_UI_WIDGET_TEXT_FIELD, "Three drafts pending") ||
      !act("Apply properties") || !act("Close side sheet") || !save()) {
    std::cerr << "Tooltip and badge fields must report missing title and description\n";
    return 1;
  }
  const auto attachments_bytes = read_design_file(attachments_path);
  const auto attachments = attachments_bytes ? decode_document(*attachments_bytes) : std::nullopt;
  if (!attachments || attachments->nodes.size() != 1 ||
      attachments->nodes[0].tooltip != TooltipProperties{"Review the report", "Reports include notes."} ||
      attachments->nodes[0].badge != BadgeProperties{"Three drafts pending", "3"}) return 1;
  ui.open(attachments_path);
  if (!fixture::layout(context.get(), 1366, 768)) return 1;
  const auto has_description = [](const plainroot_ui_widget* widget, std::string_view expected) {
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK &&
        info.description_utf8 && std::string_view(info.description_utf8, info.description_length) == expected;
  };
  if (!has_description(fixture::named(root, "Apply", PLAINROOT_UI_WIDGET_CONTAINER), "Reports include notes.") ||
      !has_description(fixture::named(root, "Apply", PLAINROOT_UI_WIDGET_BUTTON), "Three drafts pending")) return 1;

  const auto icon_path = (temporary.path / "icon-actions.json").string();
  if (write_design_file(icon_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(icon_path);
  if (!fixture::layout(context.get(), 1366, 768) || !palette_act("Floating action button") ||
      !act("Inspect selection")) return 1;
  auto* icon = const_cast<plainroot_ui_widget*>(fixture::named(root, "Bundled icon", PLAINROOT_UI_WIDGET_DROPDOWN));
  auto* fab_size = const_cast<plainroot_ui_widget*>(fixture::named(root, "FAB size", PLAINROOT_UI_WIDGET_DROPDOWN));
  if (!icon || !fab_size || plainroot_ui_dropdown_set_value_v1(icon, 0) != PLAINROOT_UI_RESULT_OK ||
      !act("Apply properties") || !fixture::named(root, "Choose a bundled icon.") ||
      plainroot_ui_dropdown_set_value_v1(icon, PLAINROOT_UI_ICON_FOLDER) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_dropdown_set_value_v1(fab_size, 2) != PLAINROOT_UI_RESULT_OK ||
      !set_property("Action ID", PLAINROOT_UI_WIDGET_TEXT_FIELD, "project.create") ||
      !act("Apply properties") || !act("Close side sheet") || !save()) return 1;
  const auto icon_bytes = read_design_file(icon_path);
  const auto icon_document = icon_bytes ? decode_document(*icon_bytes) : std::nullopt;
  if (!icon_document || icon_document->nodes.size() != 1 || icon_document->nodes[0].kind != Kind::fab ||
      icon_document->nodes[0].icon != "folder" || icon_document->nodes[0].appearance != "large" ||
      icon_document->nodes[0].action != "project.create") return 1;
  ui.open(icon_path);
  if (!fixture::layout(context.get(), 1366, 768) ||
      !fixture::named(root, "Create", PLAINROOT_UI_WIDGET_BUTTON) ||
      fixture::activate(root, "Create", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT, PLAINROOT_UI_WIDGET_BUTTON)) return 1;

  if (!palette_act("Split button") || !act("Inspect selection") ||
      !set_property("Action ID", PLAINROOT_UI_WIDGET_TEXT_FIELD, "project.publish") ||
      !set_property("Secondary action ID", PLAINROOT_UI_WIDGET_TEXT_FIELD, "project.publish") ||
      !act("Apply properties") || !fixture::named(root, "Choose a different secondary action ID.") ||
      !set_property("Secondary action ID", PLAINROOT_UI_WIDGET_TEXT_FIELD, "project.options") ||
      !act("Apply properties") || !act("Close side sheet") || !save()) return 1;
  const auto split_button_bytes = read_design_file(icon_path);
  const auto split_document = split_button_bytes ? decode_document(*split_button_bytes) : std::nullopt;
  if (!split_document || split_document->nodes.size() != 2) return 1;
  const auto split_button = std::ranges::find(split_document->nodes, Kind::split_button, &Node::kind);
  if (split_button == split_document->nodes.end() || split_button->action != "project.publish" ||
      split_button->secondary_action != "project.options") return 1;
  ui.open(icon_path);
  if (!fixture::layout(context.get(), 1366, 768) ||
      !fixture::named(root, "Split button", PLAINROOT_UI_WIDGET_SPLIT_BUTTON) ||
      fixture::activate(root, "Split button", PLAINROOT_UI_ACCESSIBILITY_ACTION_EXPAND, PLAINROOT_UI_WIDGET_SPLIT_BUTTON))
    return 1;

  {
    const auto form_path = (temporary.path / "form-fields.json").string();
    if (write_design_file(form_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
    ui.open(form_path);
    if (!fixture::layout(context.get(), 1366, 768) || !palette_act("Form field") ||
        !act("Inspect selection") || !save()) {
      std::cerr << "The palette must create a form field ready to inspect\n";
      return 1;
    }
    const auto saved_form = read_design_file(form_path);
    const auto initial_form = saved_form ? decode_document(*saved_form) : std::nullopt;
    if (!initial_form || initial_form->nodes.size() != 2 || initial_form->nodes[0].kind != Kind::form_field ||
        initial_form->nodes[1].kind != Kind::text_field) return 1;
    auto* type = const_cast<plainroot_ui_widget*>(fixture::named(root, "Input type", PLAINROOT_UI_WIDGET_DROPDOWN));
    if (!type || plainroot_ui_dropdown_set_value_v1(type, 1) != PLAINROOT_UI_RESULT_OK ||
        !set_property("Supporting text", PLAINROOT_UI_WIDGET_TEXT_AREA, "Tell us what changed.") ||
        !set_property("Required field message", PLAINROOT_UI_WIDGET_TEXT_FIELD, "Enter a summary.") ||
        !set_dimension("Spacing", "065") || !act("Apply properties") ||
        !fixture::named(root, "Enter a whole number from 0 to 64.") ||
        !set_dimension("Spacing", "012") || !act("Apply properties") || !act("Close side sheet") || !save()) {
      std::cerr << "The form inspector must validate and apply its supporting text, type, and spacing\n";
      return 1;
    }
    const auto updated_bytes = read_design_file(form_path);
    const auto edited = updated_bytes ? decode_document(*updated_bytes) : std::nullopt;
    if (!edited || edited->nodes.size() != 2 || edited->nodes[0].form_description != "Tell us what changed." ||
        edited->nodes[0].required_message != "Enter a summary." || edited->nodes[0].form_spacing != 12 ||
        edited->nodes[1].id != initial_form->nodes[1].id || edited->nodes[1].kind != Kind::text_area ||
        !undo() || !save() || read_design_file(form_path) != saved_form ||
        !redo() || !save() || read_design_file(form_path) != updated_bytes) {
      std::cerr << "The edited form must preserve its child ID and undo and redo as one edit\n";
      return 1;
    }
    ui.open(form_path);
    if (!fixture::layout(context.get(), 1366, 768)) return 1;
    const auto* form = fixture::named(root, "Form field", PLAINROOT_UI_WIDGET_FORM_FIELD);
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    if (!fixture::named(form, "Form field", PLAINROOT_UI_WIDGET_TEXT_AREA) ||
        plainroot_ui_widget_accessibility_v1(form, &info) != PLAINROOT_UI_RESULT_OK ||
        !(info.state & PLAINROOT_UI_WIDGET_STATE_INVALID)) {
      std::cerr << "Preview must reopen the text area with the authored required-input error\n";
      return 1;
    }
  }

  {
    const auto paging_path = (temporary.path / "paging.json").string();
    if (write_design_file(paging_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
    ui.open(paging_path);
    if (!fixture::layout(context.get(), 1366, 768) || !palette_act("Pagination") ||
        !act("Inspect selection") || !set_property("Page count", PLAINROOT_UI_WIDGET_TEXT_FIELD, "2") ||
        !set_property("Initial page index", PLAINROOT_UI_WIDGET_TEXT_FIELD, "2") || !act("Apply properties") ||
        !fixture::named(root, "Use zero for an empty pagination or an index below the page count.") ||
        !set_property("Initial page index", PLAINROOT_UI_WIDGET_TEXT_FIELD, "1") ||
        !set_property("Previous button label", PLAINROOT_UI_WIDGET_TEXT_FIELD, "Back a page") ||
        !act("Apply properties") || !act("Close side sheet") ||
        !palette_act("Carousel") || !palette_act("Label") || !save()) {
      std::cerr << "Authoring must validate the page bounds and add ordered carousel slides\n";
      return 1;
    }
    const auto paging_bytes = read_design_file(paging_path);
    const auto authored = paging_bytes ? decode_document(*paging_bytes) : std::nullopt;
    if (!authored || authored->nodes.size() != 4 || authored->nodes[0].kind != Kind::pagination ||
        authored->nodes[0].page_index != 1 || authored->nodes[0].page_count != 2 ||
        authored->nodes[0].previous_label != "Back a page" || authored->nodes[1].kind != Kind::carousel ||
        authored->nodes[3].parent != authored->nodes[1].id ||
        !outline_act("Carousel") || !act("Inspect selection")) return 1;
    auto* initial = const_cast<plainroot_ui_widget*>(fixture::named(root, "Initial page", PLAINROOT_UI_WIDGET_DROPDOWN));
    if (plainroot_ui_dropdown_set_value_v1(initial, authored->nodes[3].id) != PLAINROOT_UI_RESULT_OK ||
        !set_property("Previous button label", PLAINROOT_UI_WIDGET_TEXT_FIELD, "Previous slide") ||
        !act("Apply properties") || !act("Close side sheet") || !save()) return 1;
    ui.open(paging_path);
    if (!fixture::layout(context.get(), 1366, 768)) return 1;
    const auto* carousel = fixture::named(root, "Carousel", PLAINROOT_UI_WIDGET_CAROUSEL);
    uint32_t index = 0, count = 0;
    if (plainroot_ui_carousel_get_active_v1(carousel, &index, &count) != PLAINROOT_UI_RESULT_OK ||
        index != 1 || count != 2 || fixture::activate(carousel, "Previous slide") ||
        !outline_act("Slide") ||
        plainroot_ui_carousel_get_active_v1(carousel, &index, &count) != PLAINROOT_UI_RESULT_OK || index != 0) {
      std::cerr << "Preview must reopen the chosen slide and reveal outline selection with inert controls\n";
      return 1;
    }
  }

  {
    const auto chips_path = (temporary.path / "chips.json").string();
    if (write_design_file(chips_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
    ui.open(chips_path);
    if (!fixture::layout(context.get(), 1366, 768) || !palette_act("Assist chip") ||
        !palette_act("Suggestion chip") || !palette_act("Filter chip") ||
        !act("Inspect selection")) return 1;
    const auto set_switch = [&](std::string_view name, uint32_t selected) {
      auto* input = const_cast<plainroot_ui_widget*>(fixture::named(root, name, PLAINROOT_UI_WIDGET_SWITCH));
      return plainroot_ui_switch_set_checked_v1(input, selected) == PLAINROOT_UI_RESULT_OK;
    };
    if (!set_switch("Initially selected", 1) || !set_switch("Show selection indicator", 0) ||
        !act("Apply properties") || !act("Close side sheet") ||
        !palette_act("Input chip") || !act("Inspect selection") ||
        !set_property("Action ID", PLAINROOT_UI_WIDGET_TEXT_FIELD, "item.remove") ||
        !act("Apply properties") || !act("Close side sheet") || !save()) {
      std::cerr << "The chip inspector must preserve authored filter and removal settings\n";
      return 1;
    }
    const auto bytes = read_design_file(chips_path);
    const auto authored = bytes ? decode_document(*bytes) : std::nullopt;
    if (!authored || authored->nodes.size() != 4 || authored->nodes[0].kind != Kind::assist_chip ||
        authored->nodes[1].kind != Kind::suggestion_chip || authored->nodes[2].kind != Kind::filter_chip ||
        !authored->nodes[2].checked || !authored->nodes[2].hide_selection_indicator ||
        authored->nodes[3].kind != Kind::input_chip || authored->nodes[3].action != "item.remove") return 1;
    ui.open(chips_path);
    if (!fixture::layout(context.get(), 1366, 768)) return 1;
    const auto* filter = fixture::named(root, "Filter chip", PLAINROOT_UI_WIDGET_CHIP);
    uint32_t selected = 0;
    if (plainroot_ui_chip_get_selected_v1(filter, &selected) != PLAINROOT_UI_RESULT_OK || selected != 1 ||
        !fixture::named(root, "Input chip", PLAINROOT_UI_WIDGET_CHIP) ||
        fixture::activate(root, "Input chip", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT, PLAINROOT_UI_WIDGET_CHIP)) {
      std::cerr << "Preview must show selected filters and keep chip actions inactive\n";
      return 1;
    }
  }

  {
    const auto picker_path = (temporary.path / "date-time.json").string();
    if (write_design_file(picker_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
    ui.open(picker_path);
    const auto set = [&](std::string_view name, std::string_view text) {
      return set_property(name, PLAINROOT_UI_WIDGET_TEXT_FIELD, text);
    };
    const auto choose = [&](std::string_view name, int32_t value) {
      auto* input = const_cast<plainroot_ui_widget*>(fixture::named(root, name, PLAINROOT_UI_WIDGET_DROPDOWN));
      return plainroot_ui_dropdown_set_value_v1(input, value) == PLAINROOT_UI_RESULT_OK;
    };
    if (!fixture::layout(context.get(), 1366, 768) ||
        !palette_act("Date picker") || !act("Inspect selection") ||
        !set("Starting value", "2025-02-29") || !act("Apply properties") ||
        !fixture::named(root, "Enter a date as YYYY-MM-DD.") ||
        !set("Starting value", "2024-02-29") || !set("Minimum value", "2024-02-28") ||
        !set("Maximum value", "2024-03-01") || !set("Today marker (YYYY-MM-DD)", "2024-02-28") ||
        !choose("Calendar", 1) || !choose("First weekday", 2) ||
        !act("Apply properties") || !act("Close side sheet") ||
        !palette_act("Time picker") || !act("Inspect selection") ||
        !set("Starting value", "13:45") || !set("Minimum value", "14:00") ||
        !act("Apply properties") || !fixture::named(root, "Enter a starting value within the limits.") ||
        !set("Minimum value", "13:30") || !set("Maximum value", "14:15") ||
        !choose("Clock format", 1) || !choose("Initial time entry mode", 1) ||
        !set("PM label", "p.m.") || !set("Picker binding", "departure") ||
        !act("Apply properties") || !act("Close side sheet") || !save()) {
      std::cerr << "Picker authoring must reject invalid values and save a valid edit\n";
      return 1;
    }
    const auto bytes = read_design_file(picker_path);
    const auto authored = bytes ? decode_document(*bytes) : std::nullopt;
    if (!authored || authored->nodes.size() != 2) return 1;
    const auto& date = authored->nodes.front();
    const auto& time = authored->nodes.back();
    if (date.kind != Kind::date_picker || date.value != "2024-02-29" ||
        date.picker.calendar != "islamic_civil" || date.picker.first_weekday != 1 ||
        date.picker.minimum != "2024-02-28" || date.picker.maximum != "2024-03-01" ||
        date.picker.today != "2024-02-28" ||
        time.kind != Kind::time_picker || time.value != "13:45" ||
        time.picker.mode != "input" || time.picker.hour_cycle != 12 ||
        time.picker.binding != "departure" || time.picker.pm_label != "p.m." ||
        time.picker.minimum != "13:30" || time.picker.maximum != "14:15")
      return 1;
    ui.open(picker_path);
    if (!fixture::layout(context.get(), 1366, 768)) return 1;
    const auto* date_widget = fixture::named(root, "Date picker", PLAINROOT_UI_WIDGET_DATE_PICKER);
    const auto* time_widget = fixture::named(root, "Time picker", PLAINROOT_UI_WIDGET_TIME_PICKER);
    plainroot_core_civil_date_v1 selected{sizeof(selected), 0, 0, 0};
    plainroot_core_time_of_day_v1 wall_time{sizeof(wall_time), 0, 0, 0, 0};
    uint32_t has_date = 0;
    uint32_t calendar = 0;
    uint32_t mode = 0;
    if (plainroot_ui_date_picker_get_date_v1(date_widget, &selected, &has_date) != PLAINROOT_UI_RESULT_OK ||
        !has_date || selected.year != 2024 || selected.month != 2 || selected.day != 29 ||
        plainroot_ui_date_picker_get_calendar_system_v1(date_widget, &calendar) != PLAINROOT_UI_RESULT_OK ||
        calendar != PLAINROOT_UI_CALENDAR_ISLAMIC_CIVIL ||
        plainroot_ui_time_picker_get_time_v1(time_widget, &wall_time) != PLAINROOT_UI_RESULT_OK ||
        wall_time.hour != 13 || wall_time.minute != 45 ||
        plainroot_ui_time_picker_get_mode_v1(time_widget, &mode) != PLAINROOT_UI_RESULT_OK ||
        mode != PLAINROOT_UI_TIME_PICKER_INPUT ||
        fixture::activate(root, "Date picker", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, PLAINROOT_UI_WIDGET_DATE_PICKER) ||
        fixture::activate(root, "Time picker", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, PLAINROOT_UI_WIDGET_TIME_PICKER)) {
      std::cerr << "Preview must reopen the authored picker values with editing disabled\n";
      return 1;
    }
  }

  {
    const auto path = (temporary.path / "rich-text.json").string();
    if (write_design_file(path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
    ui.open(path);
    if (!fixture::layout(context.get(), 1366, 768) ||
        !palette_act("Link") || !act("Inspect selection") ||
        !set_property("Action ID", PLAINROOT_UI_WIDGET_TEXT_FIELD, "https://example.test/") ||
        !act("Apply properties") ||
        !fixture::named(root, "Use lowercase letters, digits, dots, underscores, or hyphens.") ||
        !set_property("Action ID", PLAINROOT_UI_WIDGET_TEXT_FIELD, "guide.open") ||
        !act("Apply properties") || !act("Close side sheet") ||
        !palette_act("Rich text") || !act("Inspect selection") ||
        !set_property("Span text", PLAINROOT_UI_WIDGET_TEXT_AREA, "Use ") ||
        !act("Add span")) {
      std::cerr << "Link authoring must validate host action names and rich text must add an editable span\n";
      return 1;
    }
    auto* style = const_cast<plainroot_ui_widget*>(fixture::named(root, "Span style", PLAINROOT_UI_WIDGET_DROPDOWN));
    if (plainroot_ui_dropdown_set_value_v1(style, 1) != PLAINROOT_UI_RESULT_OK ||
        !set_property("Span text", PLAINROOT_UI_WIDGET_TEXT_AREA, "the reference") ||
        !set_property("Link action ID", PLAINROOT_UI_WIDGET_TEXT_FIELD, "reference.open") ||
        !act("Move span up") || !act("Apply properties") || !act("Close side sheet") || !save()) {
      std::cerr << "Editing and moving a rich text span must preserve its style and action\n";
      return 1;
    }
    const auto bytes = read_design_file(path);
    const auto authored = bytes ? decode_document(*bytes) : std::nullopt;
    const std::vector<RichSpan> spans{{"span_2", "the reference", "bold", "reference.open"},
                                     {"span_1", "Use "}};
    if (!authored || authored->nodes.size() != 2 ||
        authored->nodes.front().kind != Kind::link || authored->nodes.front().action != "guide.open" ||
        authored->nodes.back().kind != Kind::rich_text ||
        authored->nodes.back().spans != spans)
      return 1;
    ui.open(path);
    if (!fixture::layout(context.get(), 1366, 768) ||
        !fixture::named(root, "Link", PLAINROOT_UI_WIDGET_LINK) ||
        !fixture::named(root, "Rich text", PLAINROOT_UI_WIDGET_RICH_TEXT) ||
        fixture::activate(root, "Link", PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT, PLAINROOT_UI_WIDGET_LINK)) {
      std::cerr << "Reopened preview must show native links and rich text with activation disabled\n";
      return 1;
    }
  }

  {
    const auto path = (temporary.path / "media.json").string();
    if (write_design_file(path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
    ui.open(path);
    const auto choose = [&](std::string_view name, int32_t value) {
      auto* field = const_cast<plainroot_ui_widget*>(fixture::named(root, name, PLAINROOT_UI_WIDGET_DROPDOWN));
      return plainroot_ui_dropdown_set_value_v1(field, value) == PLAINROOT_UI_RESULT_OK;
    };
    const auto field = [&](std::string_view name, std::string_view text) {
      return set_property(name, PLAINROOT_UI_WIDGET_TEXT_FIELD, text);
    };
    if (!fixture::layout(context.get(), 1366, 768) ||
        !palette_act("Image") || !act("Inspect selection") ||
        !field("Image resource ID", "../asset.png") || !act("Apply properties") ||
        !fixture::named(root, "Start with a letter or underscore. Use letters, digits, and underscores.") ||
        !field("Image resource ID", "hero") || !field("Image width", "256") ||
        !field("Image height", "112") || !choose("Image fit", 1) ||
        !act("Apply properties") || !act("Close side sheet") ||
        !palette_act("Icon") || !act("Inspect selection") ||
        !choose("Bundled icon", PLAINROOT_UI_ICON_ARROW_BACK) || !field("Icon size", "40") ||
        !choose("Icon color", 1) || !act("Decorative", PLAINROOT_UI_WIDGET_SWITCH) ||
        !act("Apply properties") || !act("Close side sheet") || !save()) {
      std::cerr << "Media authoring must validate resource keys and save the edited image and icon properties\n";
      return 1;
    }
    const auto bytes = read_design_file(path);
    const auto document = bytes ? decode_document(*bytes) : std::nullopt;
    if (!document || document->nodes.size() != 2) return 1;
    const auto& image = document->nodes[0];
    const auto& icon = document->nodes[1];
    if (image.kind != Kind::image || image.image_resource != "hero" || image.appearance != "cover" ||
        image.image_width != 256 || image.image_height != 112 ||
        icon.kind != Kind::icon || icon.icon != "arrow_back" || icon.icon_size != 40 ||
        icon.appearance != "primary" || !icon.decorative) return 1;
    ui.open(path);
    if (!fixture::layout(context.get(), 1366, 768) ||
        !fixture::named(root, "Image", PLAINROOT_UI_WIDGET_IMAGE) ||
        fixture::named(root, "Icon", PLAINROOT_UI_WIDGET_ICON)) {
      std::cerr << "Preview must retain native image geometry and hide decorative icons from the accessible tree\n";
      return 1;
    }
  }

  {
    const auto path = (temporary.path / "list.json").string();
    if (write_design_file(path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
    ui.open(path);
    const auto edit_item = [&](std::string_view name, int32_t height) {
      if (!act("Inspect selection")) return false;
      auto* field = const_cast<plainroot_ui_widget*>(
          fixture::named(root, "List item height", PLAINROOT_UI_WIDGET_DROPDOWN));
      return set_property("Widget label", PLAINROOT_UI_WIDGET_TEXT_FIELD, name) &&
          plainroot_ui_dropdown_set_value_v1(field, height) == PLAINROOT_UI_RESULT_OK &&
          act("Apply properties") && act("Close side sheet");
    };
    if (!fixture::layout(context.get(), 1366, 768) ||
        !palette_act("List item") ||
        !fixture::named(root, "Select a list to add an item.") ||
        !palette_act("List") || !edit_item("First task", 2) ||
        !palette_act("Checkbox") ||
        !palette_act("List item") || !edit_item("Second task", 3) ||
        !act("Move up") || !undo() || !redo() || !save()) {
      std::cerr << "List authoring must constrain item placement, edit variants, and undo reorder\n";
      return 1;
    }
    const auto bytes = read_design_file(path);
    const auto document = bytes ? decode_document(*bytes) : std::nullopt;
    if (!document || document->nodes.size() != 4) return 1;
    const auto& list = document->nodes.front();
    const auto items = children_of(*document, list.id);
    if (list.kind != Kind::list || items.size() != 2 ||
        items[0]->label != "Second task" || items[0]->appearance != "three_line" ||
        items[1]->label != "First task" || items[1]->appearance != "two_line" ||
        items[0]->id <= items[1]->id)
      return 1;
    ui.open(path);
    if (!fixture::layout(context.get(), 1366, 768)) return 1;
    const auto* preview = fixture::named(root, "List", PLAINROOT_UI_WIDGET_LIST);
    const auto* first_task = fixture::named(preview, "First task", PLAINROOT_UI_WIDGET_LIST_ITEM);
    if (!fixture::named(preview, "Second task", PLAINROOT_UI_WIDGET_LIST_ITEM) ||
        !fixture::named(first_task, "Checkbox", PLAINROOT_UI_WIDGET_CHECKBOX)) {
      std::cerr << "Reopening must restore native list items and their embedded controls\n";
      return 1;
    }
  }

  {
    const auto path = (temporary.path / "table.json").string();
    if (write_design_file(path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
    ui.open(path);
    const auto field = [&](std::string_view name, std::string_view text) {
      return set_property(name, PLAINROOT_UI_WIDGET_TEXT_FIELD, text);
    };
    const auto switch_column = [&](std::uint32_t direction) {
      return fixture::activate(root, "Column to edit", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS,
                               PLAINROOT_UI_WIDGET_DROPDOWN) &&
          key(PLAINROOT_UI_KEY_ENTER) && key(direction) && key(PLAINROOT_UI_KEY_ENTER);
    };
    if (!fixture::layout(context.get(), 1366, 768) ||
        !palette_act("Table") || !act("Inspect selection")) {
      std::cerr << "The table palette action must open an inspectable native table\n";
      return 1;
    }
    auto* key_type = const_cast<plainroot_ui_widget*>(
        fixture::named(root, "Item key type", PLAINROOT_UI_WIDGET_DROPDOWN));
    if (!key_type || !field("Collection ID", "workspace_files") ||
        plainroot_ui_dropdown_set_value_v1(key_type, 2) != PLAINROOT_UI_RESULT_OK ||
        !act("Add column") || !field("Text field ID", "name") || !switch_column(PLAINROOT_UI_KEY_UP) ||
        !fixture::named(root, "Each column needs a unique text field ID.") ||
        !field("Text field ID", "status") || !field("Column header", "State") ||
        !field("Column width weight", "3") || !field("Preview cell text", "Preview status") ||
        !switch_column(PLAINROOT_UI_KEY_UP) || !switch_column(PLAINROOT_UI_KEY_DOWN) ||
        !act("Move column up") || !act("Apply properties") || !act("Close side sheet") ||
        !undo() || !redo() || !save()) {
      std::cerr << "Table authoring must validate column drafts, preserve them during navigation, and support undo\n";
      return 1;
    }
    const auto bytes = read_design_file(path);
    const auto document = bytes ? decode_document(*bytes) : std::nullopt;
    if (!document || document->nodes.size() != 1) {
      std::cerr << "The table must reopen as one authored node\n";
      return 1;
    }
    const auto& table = document->nodes.front().table;
    if (table.collection != "workspace_files" || table.key_type != "u64" || table.columns.size() != 2 ||
        table.columns[0] != TableColumn{"status", "State", 3, "Preview status"} ||
        table.columns[1].field != "name") {
      std::cerr << "Unexpected reopened table collection or column order: " << *bytes << '\n';
      return 1;
    }
    ui.open(path);
    if (!fixture::layout(context.get(), 1366, 768)) {
      std::cerr << "The reopened table must lay out in the desktop workbench\n";
      return 1;
    }
    const auto* preview = fixture::named(root, "Table", PLAINROOT_UI_WIDGET_TABLE);
    const char* value = nullptr;
    uint32_t count = 0;
    if (plainroot_ui_table_get_cell_v1(preview, 0, 0, &value, &count) != PLAINROOT_UI_RESULT_OK ||
        std::string_view(value, count) != "Preview status") {
      std::cerr << "Reopening must restore the table sample cells in their new order\n";
      return 1;
    }
  }

  {
    const auto path = (temporary.path / "repeat.json").string();
    if (write_design_file(path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
    ui.open(path);
    const auto field = [&](std::string_view name, std::string_view text) {
      return set_property(name, PLAINROOT_UI_WIDGET_TEXT_FIELD, text);
    };
    if (!fixture::layout(context.get(), 1366, 768) ||
        !palette_act("Row selection") ||
        !fixture::named(root, "Select a repeat template to add row selection.") ||
        !palette_act("Repeat") || !palette_act("Label") ||
        !act("Inspect selection") || !field("Widget label", "Sample task") ||
        !field("Model field ID", "title") || !act("Apply properties") || !act("Close side sheet") ||
        !palette_act("Row selection") || !act("Inspect selection") ||
        !field("Model field ID", "title") || !act("Apply properties") ||
        !fixture::named(root, "Use different field IDs for text and selection.") ||
        !field("Model field ID", "selected") || !act("Checked in preview", PLAINROOT_UI_WIDGET_SWITCH) ||
        !act("Apply properties") || !act("Close side sheet") || !undo() || !redo() || !save()) {
      std::cerr << "Repeat authoring must edit scoped model fields and preserve an undoable row selection\n";
      return 1;
    }
    const auto bytes = read_design_file(path);
    const auto document = bytes ? decode_document(*bytes) : std::nullopt;
    if (!document || document->nodes.size() != 4) {
      std::cerr << "Repeat authoring must save a template and two controls: " << bytes.value_or("") << '\n';
      return 1;
    }
    const auto& repeated = document->nodes.front();
    const auto fields = repeat_fields(*document, repeated.id);
    if (repeated.kind != Kind::repeat || !fields || *fields != CollectionFields{{"selected", "bool"}, {"title", "text"}} ||
        document->nodes.back().kind != Kind::row_selection || !document->nodes.back().checked) {
      std::cerr << "Unexpected saved Repeat model or selection: " << *bytes << '\n';
      return 1;
    }
    ui.open(path);
    if (!fixture::layout(context.get(), 1366, 768) ||
        !fixture::named(root, "Sample task", PLAINROOT_UI_WIDGET_LABEL) ||
        !fixture::named(root, "Row selection", PLAINROOT_UI_WIDGET_CHECKBOX)) {
      std::cerr << "Reopening must restore the bound sample caption and native row selection\n";
      return 1;
    }
  }

  {
    const auto path = (temporary.path / "navigation_drawer.json").string();
    if (write_design_file(path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
    ui.open(path);
    const auto field = [&](std::string_view name, std::string_view text) {
      return set_property(name, PLAINROOT_UI_WIDGET_TEXT_FIELD, text);
    };
    if (!fixture::layout(context.get(), 1366, 768) ||
        !palette_act("Navigation drawer") || !act("Inspect selection") ||
        !act("Add option") || !field("Route ID", "workspace") || !act("Apply properties") ||
        !fixture::named(root, "Each destination needs a unique route ID.") ||
        !field("Route ID", "settings") || !field("Option label", "Settings") ||
        !act("Move option up") || !act("Compact navigation rail", PLAINROOT_UI_WIDGET_SWITCH) ||
        !act("Apply properties") || !act("Close side sheet") || !undo() || !redo() || !save()) {
      std::cerr << "Drawer inspector must validate, reorder, and save stable destinations and rail presentation\n";
      return 1;
    }
    const auto bytes = read_design_file(path);
    const auto document = bytes ? decode_document(*bytes) : std::nullopt;
    const SelectionProperties expected{{{2, "Settings", "", "settings"}, {1, "Home", "home", "workspace"}}, 1, true};
    if (!document || document->nodes.size() != 1 || document->nodes.front().selection != expected) {
      std::cerr << "Unexpected saved navigation drawer: " << bytes.value_or("") << '\n';
      return 1;
    }
    ui.open(path);
    if (!fixture::layout(context.get(), 1366, 768) ||
        !fixture::named(root, "Home", PLAINROOT_UI_WIDGET_NAVIGATION_DRAWER_ITEM) ||
        !fixture::named(root, "Settings", PLAINROOT_UI_WIDGET_NAVIGATION_DRAWER_ITEM)) return 1;
  }

  {
    const auto path = (temporary.path / "app_bar.json").string();
    if (write_design_file(path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
    ui.open(path);
    const auto add = [&](std::string_view name) { return palette_act(name); };
    const auto add_successfully = [&](std::string_view name) {
      if (add(name) && fixture::named(root, "Widget added.")) return true;
      std::cerr << "Could not add " << name << " to the outline\n";
      return false;
    };
    const auto select = [&](std::string_view name) { return outline_act(name); };
    if (!fixture::layout(context.get(), 1366, 768) || !add("Menu item") ||
        !fixture::named(root, "Select a menu or submenu to add an entry.") ||
        !add_successfully("App bar") || !add_successfully("App bar action") || !add_successfully("Action menu") ||
        !add_successfully("Menu separator") || !add_successfully("Submenu") || !add_successfully("Menu item") ||
        !act("Inspect selection") || !set_property("Action ID", PLAINROOT_UI_WIDGET_TEXT_FIELD, "workspace.export") ||
        !act("Action enabled", PLAINROOT_UI_WIDGET_SWITCH) ||
        !act("Apply properties") || !act("Close side sheet") || !select("App bar") || !act("Inspect selection")) {
      std::cerr << "App bar authoring must create a nested menu and edit its command\n";
      return 1;
    }
    auto* leading = const_cast<plainroot_ui_widget*>(
        fixture::named(root, "Leading action", PLAINROOT_UI_WIDGET_DROPDOWN));
    if (!leading || plainroot_ui_dropdown_set_value_v1(leading, 2) != PLAINROOT_UI_RESULT_OK ||
        !act("Apply properties") || !act("Close side sheet") || !undo() || !redo() || !save()) {
      std::cerr << "App bar leading selection must be undoable and persist\n";
      return 1;
    }
    const auto bytes = read_design_file(path);
    const auto document = bytes ? decode_document(*bytes) : std::nullopt;
    if (!document || document->nodes.size() != 6 || document->nodes.front().header_action != 2 ||
        document->nodes.back().action != "workspace.export" || !document->nodes.back().disabled ||
        document->nodes.back().parent != 5) {
      std::cerr << "Unexpected saved app bar or menu: " << bytes.value_or("") << '\n';
      return 1;
    }
    ui.open(path);
    if (!fixture::layout(context.get(), 1366, 768) ||
        !fixture::named(root, "App bar", PLAINROOT_UI_WIDGET_LABEL) || !select("Action menu") ||
        !fixture::named(root, "Menu item", PLAINROOT_UI_WIDGET_MENU_ITEM) ||
        !fixture::named(root, "Menu separator", PLAINROOT_UI_WIDGET_MENU_SEPARATOR)) {
      std::cerr << "Selecting a reopened menu must reveal its read-only layout\n";
      return 1;
    }
  }

  const auto dropdown_path = (temporary.path / "dropdown.json").string();
  const auto switch_option = [&](std::uint32_t direction) {
    return fixture::activate(root, "Option to edit", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS,
                             PLAINROOT_UI_WIDGET_DROPDOWN) &&
        key(PLAINROOT_UI_KEY_ENTER) && key(direction) && key(PLAINROOT_UI_KEY_ENTER);
  };
  if (write_design_file(dropdown_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(dropdown_path);
  if (!fixture::layout(context.get(), 1366, 768) || !palette_act("Dropdown") ||
      !act("Inspect selection") || !act("Add option") ||
      !set_property("Option label", PLAINROOT_UI_WIDGET_TEXT_FIELD, "Development") ||
      !set_property("Option value", PLAINROOT_UI_WIDGET_TEXT_FIELD, "2") ||
      !switch_option(PLAINROOT_UI_KEY_UP) || !fixture::named(root, "Each option needs a unique value.") ||
      !set_property("Option value", PLAINROOT_UI_WIDGET_TEXT_FIELD, "-7") ||
      !switch_option(PLAINROOT_UI_KEY_UP) || !switch_option(PLAINROOT_UI_KEY_DOWN) ||
      !act("Move option down") ||
      !fixture::activate(root, "Initial option", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, PLAINROOT_UI_WIDGET_DROPDOWN) ||
      !key(PLAINROOT_UI_KEY_ENTER) || !key(PLAINROOT_UI_KEY_ESCAPE) || !sheet("Properties") ||
      !key(PLAINROOT_UI_KEY_ENTER) || !key(PLAINROOT_UI_KEY_DOWN) || !key(PLAINROOT_UI_KEY_DOWN) ||
      !key(PLAINROOT_UI_KEY_ENTER) || !act("Apply properties") ||
      !act("Close side sheet") || !undo() || !redo() || !save()) {
    std::cerr << "Dropdown options must support editing, reordering, keyboard selection, and undo\n";
    return 1;
  }
  const auto dropdown_bytes = read_design_file(dropdown_path);
  const auto dropdown = dropdown_bytes ? decode_document(*dropdown_bytes) : std::nullopt;
  const SelectionProperties expected{{{1, "First option"}, {2, "Second option"}, {-7, "Development"}}, -7};
  if (!dropdown || dropdown->nodes.size() != 1 || dropdown->nodes.front().selection != expected) {
    std::cerr << "Saving must preserve dropdown values, option order, and initial selection\n";
    return 1;
  }
  ui.open(dropdown_path);
  const auto selected_dropdown = [&](std::int32_t expected_value) {
    const auto* preview = fixture::named(root, "Rendered design");
    const auto* dropdown = fixture::named(preview, "Dropdown", PLAINROOT_UI_WIDGET_DROPDOWN);
    std::int32_t selected = 0;
    std::uint32_t present = 0;
    return plainroot_ui_dropdown_get_value_v1(dropdown, &selected, &present) == PLAINROOT_UI_RESULT_OK &&
        present && selected == expected_value;
  };
  if (!fixture::layout(context.get(), 1366, 768) || !selected_dropdown(-7) ||
      !act("Inspect selection") || !act("Remove option") || !act("Apply properties") ||
      !selected_dropdown(2) || !act("Close side sheet") || !undo() || !selected_dropdown(-7)) {
    std::cerr << "Removing the initial option must choose a replacement and remain undoable\n";
    return 1;
  }

  const auto choices_path = (temporary.path / "selection.json").string();
  if (write_design_file(choices_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(choices_path);
  if (!fixture::layout(context.get(), 1366, 768)) return 1;
  for (const auto* caption : {"Radio group", "List box", "Button group"}) {
    if (!palette_act(caption) || !act("Inspect selection")) return 1;
    auto* initial = const_cast<plainroot_ui_widget*>(
        fixture::named(root, "Initial option", PLAINROOT_UI_WIDGET_DROPDOWN));
    auto* icon = const_cast<plainroot_ui_widget*>(fixture::named(root, "Option icon", PLAINROOT_UI_WIDGET_DROPDOWN));
    if (std::string_view(caption) == "Button group") {
      if (!icon || plainroot_ui_dropdown_set_value_v1(icon, PLAINROOT_UI_ICON_MENU) != PLAINROOT_UI_RESULT_OK ||
          !act("Update option")) return 1;
      initial = const_cast<plainroot_ui_widget*>(fixture::named(root, "Initial option", PLAINROOT_UI_WIDGET_DROPDOWN));
    } else if (icon) {
      return 1;
    }
    if (plainroot_ui_dropdown_set_value_v1(initial, 2) != PLAINROOT_UI_RESULT_OK ||
        !act("Apply properties") || !act("Close side sheet")) return 1;
  }

  if (!save()) return 1;
  const auto choices_bytes = read_design_file(choices_path);
  const auto choices = choices_bytes ? decode_document(*choices_bytes) : std::nullopt;
  if (!choices || choices->nodes.size() != 3 || choices->nodes[0].kind != Kind::radio_group ||
      choices->nodes[1].kind != Kind::list_box || choices->nodes[2].kind != Kind::button_group) return 1;
  for (const auto& node : choices->nodes)
    if (node.selection.initial != 2 ||
        node.selection.options.front().icon != (node.kind == Kind::button_group ? "menu" : "")) return 1;
  ui.open(choices_path);
  if (!fixture::layout(context.get(), 1366, 768)) return 1;
  const auto* choices_preview = fixture::named(root, "Rendered design");
  for (const auto& [name, role] : {std::pair{"Radio group", PLAINROOT_UI_WIDGET_RADIO_GROUP},
                                  std::pair{"List box", PLAINROOT_UI_WIDGET_LIST_BOX},
                                  std::pair{"Button group", PLAINROOT_UI_WIDGET_BUTTON_GROUP}}) {
    const auto* selected = fixture::named(fixture::named(choices_preview, name, role), "Second option");
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    if (plainroot_ui_widget_accessibility_v1(selected, &info) != PLAINROOT_UI_RESULT_OK ||
        !(info.state & PLAINROOT_UI_WIDGET_STATE_SELECTED)) {
      std::cerr << name << " must reopen with its authored selection\n";
      return 1;
    }
  }

  const auto fields_path = (temporary.path / "field-variants.json").string();
  if (write_design_file(fields_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(fields_path);
  if (!fixture::layout(context.get(), 1366, 768) || !palette_act("Search field") ||
      !act("Inspect selection") || !set_property("Initial text", PLAINROOT_UI_WIDGET_TEXT_FIELD, "draft") ||
      !set_property("Placeholder", PLAINROOT_UI_WIDGET_TEXT_FIELD, "Search by name") ||
      !set_property("Enter action ID", PLAINROOT_UI_WIDGET_TEXT_FIELD, "workspace.find") ||
      !act("Apply properties") || !act("Close side sheet") ||
      !palette_act("Password field") || !act("Inspect selection") ||
      fixture::named(root, "Initial text", PLAINROOT_UI_WIDGET_TEXT_FIELD) ||
      !set_property("Placeholder", PLAINROOT_UI_WIDGET_TEXT_FIELD, "Enter an access code") ||
      !set_property("Enter action ID", PLAINROOT_UI_WIDGET_TEXT_FIELD, "Bad ID") ||
      !act("Apply properties") ||
      !fixture::named(root, "Use lowercase letters, digits, dots, underscores, or hyphens.") ||
      !set_property("Enter action ID", PLAINROOT_UI_WIDGET_TEXT_FIELD, "workspace.unlock") ||
      !act("Apply properties") || !act("Close side sheet") || !save()) {
    std::cerr << "Search and password fields must expose their own authored properties\n";
    return 1;
  }
  const auto fields_bytes = read_design_file(fields_path);
  const auto fields = fields_bytes ? decode_document(*fields_bytes) : std::nullopt;
  if (!fields || fields->nodes.size() != 2 || fields->nodes[0].value != "draft" ||
      fields->nodes[0].action != "workspace.find" || fields->nodes[1].kind != Kind::password_field ||
      !fields->nodes[1].value.empty() || fields->nodes[1].action != "workspace.unlock") return 1;
  ui.open(fields_path);
  if (!fixture::layout(context.get(), 1366, 768) ||
      !fixture::named(fixture::named(root, "Rendered design"), "Password field", PLAINROOT_UI_WIDGET_TEXT_FIELD))
    return 1;

  const auto appearance_path = (temporary.path / "appearance.json").string();
  if (write_design_file(appearance_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(appearance_path);
  const auto select_next = [&](std::string_view name) {
    return fixture::activate(root, name, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, PLAINROOT_UI_WIDGET_DROPDOWN) &&
        key(PLAINROOT_UI_KEY_ENTER) && key(PLAINROOT_UI_KEY_DOWN) && key(PLAINROOT_UI_KEY_ENTER);
  };
  const auto preview_label_height = [&] {
    const auto* preview = fixture::named(root, "Rendered design");
    return widget_bounds(fixture::named(preview, "Label", PLAINROOT_UI_WIDGET_LABEL)).height;
  };
  if (!fixture::layout(context.get(), 1366, 768) || !palette_act("Label") ||
      !act("Inspect selection")) return 1;
  const auto default_height = preview_label_height();
  if (default_height <= 0 || !select_next("Typography") || !select_next("Type size") ||
      preview_label_height() != default_height || !act("Apply properties") ||
      preview_label_height() <= default_height || !act("Close side sheet") ||
      !undo() || preview_label_height() != default_height || !redo() ||
      preview_label_height() <= default_height || !palette_act("Button") ||
      !act("Inspect selection") || !select_next("Button style") || !select_next("Button style") ||
      !act("Apply properties") || !act("Close side sheet") || !save()) {
    std::cerr << "Typography and style must be editable, previewed on Apply, and undoable\n";
    return 1;
  }
  const auto appearance_bytes = read_design_file(appearance_path);
  const auto styled = appearance_bytes ? decode_document(*appearance_bytes) : std::nullopt;
  if (!styled || styled->nodes.size() != 2 || styled->nodes[0].appearance != "display_medium" ||
      styled->nodes[1].appearance != "tonal") return 1;
  ui.open(appearance_path);
  if (!fixture::layout(context.get(), 1366, 768) || preview_label_height() <= default_height ||
      !act("Inspect selection") ||
      !fixture::activate(root, "Typography", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, PLAINROOT_UI_WIDGET_DROPDOWN) ||
      !key(PLAINROOT_UI_KEY_ENTER) || !key(PLAINROOT_UI_KEY_UP) || !key(PLAINROOT_UI_KEY_ENTER) ||
      !act("Apply properties") || preview_label_height() != default_height) {
    std::cerr << "Reopened typography must retain its role and allow a reset to Automatic\n";
    return 1;
  }

  const auto card_path = (temporary.path / "card.json").string();
  if (write_design_file(card_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(card_path);
  const auto checkbox_preview_is = [&](uint32_t expected) {
    const auto* preview = fixture::named(root, "Rendered design");
    const auto* checkbox = fixture::named(preview, "Checkbox", PLAINROOT_UI_WIDGET_CHECKBOX);
    uint32_t checked = 0;
    return plainroot_ui_checkbox_get_checked_v1(checkbox, &checked) == PLAINROOT_UI_RESULT_OK &&
        checked == expected;
  };
  if (!fixture::layout(context.get(), 1366, 768) || !palette_act("Card") ||
      !act("Inspect selection") || !select_next("Card style") || !select_next("Card style") ||
      !set_dimension("Flex weight", "002") || !act("Apply properties") || !act("Close side sheet") ||
      !palette_act("Checkbox") || !checkbox_preview_is(0) ||
      !act("Inspect selection") || !act("Initially checked", PLAINROOT_UI_WIDGET_SWITCH) ||
      !act("Apply properties") || !checkbox_preview_is(1) || !act("Close side sheet") ||
      !undo() || !checkbox_preview_is(0) || !redo() || !checkbox_preview_is(1) || !save()) {
    std::cerr << "The card and checkbox properties must preview and remain undoable\n";
    return 1;
  }
  const auto card_bytes = read_design_file(card_path);
  const auto card_design = card_bytes ? decode_document(*card_bytes) : std::nullopt;
  if (!card_design || card_design->nodes.size() != 2 ||
      card_design->nodes[0].kind != Kind::card || card_design->nodes[0].appearance != "outlined" ||
      card_design->nodes[0].flex != 2 || card_design->nodes[1].kind != Kind::checkbox ||
      card_design->nodes[1].parent != card_design->nodes[0].id || !card_design->nodes[1].checked)
    return 1;
  ui.open(card_path);
  if (!fixture::layout(context.get(), 1366, 768) || !checkbox_preview_is(1)) return 1;

  const auto feedback_path = (temporary.path / "feedback.json").string();
  if (write_design_file(feedback_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(feedback_path);
  if (!fixture::layout(context.get(), 1366, 768) || !palette_act("Row") ||
      !palette_act("Divider") || !act("Inspect selection") ||
      !select_next("Divider orientation") || !select_next("Divider orientation") ||
      !act("Apply properties") || !act("Close side sheet") ||
      !palette_act("Callout") || !act("Inspect selection") ||
      !select_next("Callout tone") || !select_next("Callout tone") || !select_next("Callout tone") ||
      !act("Apply properties") || !act("Close side sheet") ||
      !palette_act("Paragraph") || !save()) {
    std::cerr << "Callout tone and divider orientation must be editable with the keyboard\n";
    return 1;
  }
  const auto feedback_bytes = read_design_file(feedback_path);
  const auto feedback = feedback_bytes ? decode_document(*feedback_bytes) : std::nullopt;
  if (!feedback || feedback->nodes.size() != 4 || feedback->nodes[1].kind != Kind::divider ||
      feedback->nodes[1].appearance != "vertical" || feedback->nodes[2].kind != Kind::callout ||
      feedback->nodes[2].appearance != "warning" || feedback->nodes[3].parent != feedback->nodes[2].id)
    return 1;
  ui.open(feedback_path);
  if (!fixture::layout(context.get(), 1366, 768)) return 1;
  const auto* feedback_preview = fixture::named(root, "Rendered design");
  const auto line = widget_bounds(fixture::named(feedback_preview, "Divider", PLAINROOT_UI_WIDGET_DIVIDER));
  if (line.width != 1 || line.height <= 1 ||
      !fixture::named(feedback_preview, "Callout", PLAINROOT_UI_WIDGET_CALLOUT)) {
    std::cerr << "The reopened preview must show a vertical divider and a native callout\n";
    return 1;
  }

  const auto scroll_path = (temporary.path / "scroll.json").string();
  if (write_design_file(scroll_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(scroll_path);
  if (!fixture::layout(context.get(), 1366, 768) ||
      !palette_act("Two-axis scroll area") || !act("Inspect selection") ||
      !set_dimension("Scroll viewport width", "220") || !set_dimension("Scroll viewport height", "144") ||
      !set_dimension("Fixed content width", "800") || !act("Apply properties") ||
      !fixture::named(root, "Set both fixed content dimensions, or use zero for both.") ||
      !set_dimension("Fixed content height", "600") || !act("Apply properties") ||
      !act("Close side sheet") || !palette_act("Label") || !save()) {
    std::cerr << "The scroll properties must reject a missing dimension and save a valid pair\n";
    return 1;
  }
  const auto scroll_bytes = read_design_file(scroll_path);
  const auto scroll_design = scroll_bytes ? decode_document(*scroll_bytes) : std::nullopt;
  if (!scroll_design || scroll_design->nodes.size() != 2) return 1;
  const auto& area = scroll_design->nodes.front();
  if (area.kind != Kind::scroll_area || area.viewport_width != 220 || area.viewport_height != 144 ||
      area.content_width != 800 || area.content_height != 600 || scroll_design->nodes[1].parent != area.id)
    return 1;

  const auto grid_path = (temporary.path / "fixed-grid.json").string();
  if (write_design_file(grid_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(grid_path);
  if (!fixture::layout(context.get(), 1366, 768) ||
      !palette_act("Fixed grid") || !act("Inspect selection") ||
      !set_dimension("Columns", "000") || !act("Apply properties") ||
      !fixture::named(root, "Enter a whole number from 1 to 12.") ||
      !set_dimension("Columns", "002") || !set_dimension("Spacing", "014") ||
      !set_dimension("Row spacing", "020") || !set_dimension("Flex weight", "003") ||
      !act("Apply properties") || !act("Close side sheet") ||
      !palette_act("Label") || !save()) {
    std::cerr << "The fixed grid must accept bounded column and spacing settings\n";
    return 1;
  }
  const auto grid_bytes = read_design_file(grid_path);
  const auto grid_design = grid_bytes ? decode_document(*grid_bytes) : std::nullopt;
  if (!grid_design || grid_design->nodes.size() != 2) return 1;
  const auto& grid = grid_design->nodes.front();
  if (grid.kind != Kind::grid || grid.columns != 2 || grid.spacing != 14 ||
      grid.row_spacing != 20 || grid.flex != 3 || grid_design->nodes[1].parent != grid.id)
    return 1;
  ui.open(grid_path);
  if (!fixture::layout(context.get(), 1366, 768)) return 1;
  const auto* grid_preview = fixture::named(root, "Rendered design");
  if (!fixture::named(fixture::named(grid_preview, "Fixed grid"), "Label", PLAINROOT_UI_WIDGET_LABEL))
    return 1;

  const auto alignment_path = (temporary.path / "alignment.json").string();
  if (write_design_file(alignment_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(alignment_path);
  if (!fixture::layout(context.get(), 1366, 768) || !palette_act("Alignment") ||
      !act("Inspect selection") || !select_next("Horizontal alignment") ||
      !select_next("Horizontal alignment") || !select_next("Horizontal alignment") ||
      !select_next("Vertical alignment") || !select_next("Vertical alignment") ||
      !set_dimension("Flex weight", "001") ||
      !act("Apply properties") || !act("Close side sheet") ||
      !palette_act("Label") || !save()) {
    std::cerr << "Alignment choices must be editable and saved by keyboard\n";
    return 1;
  }
  const auto alignment_bytes = read_design_file(alignment_path);
  const auto alignment_design = alignment_bytes ? decode_document(*alignment_bytes) : std::nullopt;
  if (!alignment_design || alignment_design->nodes.size() != 2 ||
      alignment_design->nodes[0].horizontal_alignment != "end" ||
      alignment_design->nodes[0].vertical_alignment != "center" || alignment_design->nodes[0].flex != 1)
    return 1;
  ui.open(alignment_path);
  if (!fixture::layout(context.get(), 1366, 768)) return 1;
  const auto* alignment_preview = fixture::named(fixture::named(root, "Rendered design"), "Alignment");
  const auto box = widget_bounds(alignment_preview);
  const auto aligned = widget_bounds(fixture::named(alignment_preview, "Label", PLAINROOT_UI_WIDGET_LABEL));
  if (aligned.width <= 0 || aligned.x <= box.x || box.height < aligned.height + 100 ||
      std::abs(box.width - widget_bounds(viewport).width) > 1 ||
      std::abs(aligned.x + aligned.width - box.x - box.width) > 1 ||
      std::abs(aligned.y + aligned.height * 0.5F - box.y - box.height * 0.5F) > 1) {
    std::cerr << "Alignment must use the width and height available in the preview viewport\n";
    return 1;
  }

  const auto split_path = (temporary.path / "split.json").string();
  if (write_design_file(split_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(split_path);
  constexpr auto split_role = PLAINROOT_UI_WIDGET_SPLIT_PANE;
  if (!fixture::layout(context.get(), 1366, 768) || !palette_act("Split pane") ||
      !act("Inspect selection") || !set_dimension("Divider size", "000") || !act("Apply properties") ||
      !fixture::named(root, "Enter a whole number from 1 to 64.") ||
      !set_dimension("Divider size", "012") || !set_dimension("First pane percentage", "045") ||
      !set_dimension("First pane minimum", "040") || !set_dimension("Second pane minimum", "070") ||
      !set_dimension("Flex weight", "001") || !act("Apply properties") || !act("Close side sheet") ||
      !palette_act("Label") || !palette_act("Paragraph") || !save())
    return 1;
  const auto split_bytes = read_design_file(split_path);
  const auto split_design = split_bytes ? decode_document(*split_bytes) : std::nullopt;
  if (!split_design || split_design->nodes.size() != 3) return 1;
  const auto& split = split_design->nodes.front();
  if (split.kind != Kind::split_pane || split.first_percent != 45 || split.first_minimum != 40 ||
      split.second_minimum != 70 || split.divider_size != 12 || split.flex != 1 ||
      children_of(*split_design, split.id).size() != 2)
    return 1;
  ui.open(split_path);
  if (!fixture::layout(context.get(), 1366, 768) ||
      !fixture::activate(root, "Split pane", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, split_role) ||
      !key(PLAINROOT_UI_KEY_RIGHT))
    return 1;
  float preview_ratio = 0;
  if (plainroot_ui_split_pane_get_ratio_v1(fixture::named(root, "Split pane", split_role), &preview_ratio) !=
          PLAINROOT_UI_RESULT_OK || std::abs(preview_ratio - 0.45F) > 0.001F) {
    std::cerr << "Preview must keep the authored split when a divider has keyboard focus\n";
    return 1;
  }

  const auto tabs_path = (temporary.path / "tabs.json").string();
  if (write_design_file(tabs_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(tabs_path);
  if (!fixture::layout(context.get(), 1366, 768) || !palette_act("Tabs") ||
      !palette_act("Label") || !palette_act("Tab page") ||
      !palette_act("Button") || !save()) {
    std::cerr << "Adding a tab group must start a page and allow authoring the next page\n";
    return 1;
  }
  const auto tabs_bytes = read_design_file(tabs_path);
  const auto tabs = tabs_bytes ? decode_document(*tabs_bytes) : std::nullopt;
  if (!tabs || tabs->nodes.size() != 5) return 1;
  const auto pages = children_of(*tabs, tabs->nodes.front().id);
  if (pages.size() != 2 || pages[0]->kind != Kind::tab_page || pages[1]->kind != Kind::tab_page)
    return 1;
  constexpr auto tabs_role = PLAINROOT_UI_WIDGET_TABS;
  uint32_t page_index = 0;
  if (plainroot_ui_tabs_get_active_v1(fixture::named(root, "Tabs", tabs_role), &page_index) !=
          PLAINROOT_UI_RESULT_OK || page_index != 1) {
    std::cerr << "The preview must reveal the page containing the edited widget\n";
    return 1;
  }
  ui.open(tabs_path);
  if (!fixture::layout(context.get(), 1366, 768) ||
      plainroot_ui_tabs_get_active_v1(fixture::named(root, "Tabs", tabs_role), &page_index) !=
          PLAINROOT_UI_RESULT_OK || page_index != 0 || !act("Inspect selection")) {
    std::cerr << "Reopening must use the initial tab saved on disk\n";
    return 1;
  }
  auto* initial = const_cast<plainroot_ui_widget*>(fixture::named(root, "Initial tab", PLAINROOT_UI_WIDGET_DROPDOWN));
  if (plainroot_ui_dropdown_set_value_v1(initial, pages[1]->id) != PLAINROOT_UI_RESULT_OK ||
      !act("Apply properties") || !act("Close side sheet") || !save()) return 1;
  ui.open(tabs_path);
  if (!fixture::layout(context.get(), 1366, 768) ||
      plainroot_ui_tabs_get_active_v1(fixture::named(root, "Tabs", tabs_role), &page_index) !=
          PLAINROOT_UI_RESULT_OK || page_index != 1) {
    std::cerr << "Reopening the design must show the saved initial tab\n";
    return 1;
  }

  const auto switcher_path = (temporary.path / "switcher.json").string();
  if (write_design_file(switcher_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(switcher_path);
  if (!fixture::layout(context.get(), 1366, 768) || !palette_act("View switcher") ||
      !palette_act("Label") || !palette_act("Button") || !save()) {
    std::cerr << "The palette must insert a view switcher with two pages\n";
    return 1;
  }
  const auto switcher_bytes = read_design_file(switcher_path);
  const auto switcher = switcher_bytes ? decode_document(*switcher_bytes) : std::nullopt;
  if (!switcher || switcher->nodes.size() != 3) {
    std::cerr << "The saved switcher must include both authored pages\n";
    return 1;
  }
  constexpr auto switcher_role = PLAINROOT_UI_WIDGET_VIEW_SWITCHER;
  const auto preview_switcher = [&] {
    return fixture::named(fixture::named(root, "Rendered design"), "View switcher", switcher_role);
  };
  if (plainroot_ui_view_switcher_get_active_v1(preview_switcher(), &page_index) !=
          PLAINROOT_UI_RESULT_OK || page_index != 1) {
    std::cerr << "The preview must show the page containing the outline selection\n";
    return 1;
  }
  ui.open(switcher_path);
  if (!fixture::layout(context.get(), 1366, 768) || !act("Inspect selection") ||
      !set_property("Page binding", PLAINROOT_UI_WIDGET_TEXT_FIELD, "bad key") ||
      !act("Apply properties") ||
      !fixture::named(root, "Use a unique page binding with letters, digits, and underscores.") ||
      !set_property("Page binding", PLAINROOT_UI_WIDGET_TEXT_FIELD, "workspace_mode") ||
      !select_next("Page transition")) {
    std::cerr << "View switcher binding and transition must be editable in the inspector\n";
    return 1;
  }
  auto* start_page = const_cast<plainroot_ui_widget*>(
      fixture::named(root, "Initial page", PLAINROOT_UI_WIDGET_DROPDOWN));
  if (plainroot_ui_dropdown_set_value_v1(start_page, switcher->nodes.back().id) != PLAINROOT_UI_RESULT_OK ||
      !act("Apply properties") || !act("Close side sheet") || !save()) {
    std::cerr << "The switcher must save the selected page and binding\n";
    return 1;
  }
  ui.open(switcher_path);
  if (!fixture::layout(context.get(), 1366, 768) || plainroot_ui_view_switcher_get_active_v1(
          preview_switcher(), &page_index) != PLAINROOT_UI_RESULT_OK || page_index != 1) {
    std::cerr << "Reopening must show the authored initial page\n";
    return 1;
  }

  const auto disclosure_path = (temporary.path / "disclosure.json").string();
  if (write_design_file(disclosure_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(disclosure_path);
  constexpr auto disclosure_role = PLAINROOT_UI_WIDGET_DISCLOSURE;
  const auto disclosure = [&] {
    return fixture::named(fixture::named(root, "Rendered design"), "Disclosure", disclosure_role);
  };
  const auto is_expanded = [&](uint32_t expected) {
    uint32_t state = 0;
    return plainroot_ui_disclosure_get_expanded_v1(disclosure(), &state) == PLAINROOT_UI_RESULT_OK && state == expected;
  };
  if (!fixture::layout(context.get(), 1366, 768) || !palette_act("Disclosure") ||
      !is_expanded(0) || !palette_act("Label") || !is_expanded(1) ||
      !palette_act("Button") || !is_expanded(1) ||
      !outline_act("Disclosure") || !is_expanded(0) || !act("Inspect selection")) {
    std::cerr << "Preview must reveal the selected disclosure body and restore the authored default\n";
    return 1;
  }
  auto* header_action = const_cast<plainroot_ui_widget*>(
      fixture::named(root, "Header action", PLAINROOT_UI_WIDGET_DROPDOWN));
  if (plainroot_ui_dropdown_set_value_v1(header_action, 3) != PLAINROOT_UI_RESULT_OK ||
      !act("Initially expanded", PLAINROOT_UI_WIDGET_SWITCH) || !act("Apply properties") ||
      !act("Close side sheet") || !save()) {
    std::cerr << "Disclosure must save its expanded default and header action\n";
    return 1;
  }
  ui.open(disclosure_path);
  const auto disclosure_bytes = read_design_file(disclosure_path);
  const auto saved_disclosure = disclosure_bytes ? decode_document(*disclosure_bytes) : std::nullopt;
  if (!saved_disclosure || saved_disclosure->nodes.size() != 3 ||
      saved_disclosure->nodes.front().header_action != saved_disclosure->nodes.back().id ||
      !fixture::layout(context.get(), 1366, 768) || !is_expanded(1)) {
    std::cerr << "Reopening must restore the authored disclosure properties\n";
    return 1;
  }

  const auto project_path = (temporary.path / "application.json").string();
  const auto source = argc == 3 ? read_design_file(argv[1]) : std::nullopt;
  if (!source || write_design_file(project_path, *source) != PLAINROOT_CORE_FS_OK) return 1;
  if (!check_application_settings((temporary.path / "application-settings.json").string(), *source)) {
    std::cerr << "Application settings must validate and save shortcut and About changes\n";
    return 1;
  }
  const auto code_project = decode_application(*source);
  if (!code_project ||
      !check_reusable_views((temporary.path / "reusable-wide.json").string(), *code_project, 1366, 768, PLAINROOT_UI_TEXT_LTR) ||
      !check_reusable_views((temporary.path / "reusable-compact.json").string(), *code_project, 390, 844, PLAINROOT_UI_TEXT_RTL))
    return 1;
  ui.open(project_path);
  if (!fixture::layout(context.get(), 1366, 768) || !fixture::named(root, "Main heading")) return 1;
  const auto expanded_view = expand_view(*code_project, code_project->views.front());
  const auto expanded_sources = expanded_view ? generate_views(*expanded_view) : std::nullopt;
  if (!expanded_sources || !act("Code", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION) ||
      !act("C++", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION)) return 1;
  auto* project_code = const_cast<plainroot_ui_widget*>(
      fixture::named(root, "Generated code", PLAINROOT_UI_WIDGET_SCROLL_AREA));
  const auto position = expanded_sources->cpp.find("\"Document heading\"");
  std::uint64_t occurrence = 0;
  if (position == std::string::npos ||
      plainroot_ui_code_block_select_range_v1(project_code, position, position) != PLAINROOT_UI_RESULT_OK ||
      !act("Reveal widget in Blueprint", PLAINROOT_UI_WIDGET_BUTTON) ||
      plainroot_ui_tree_get_selected_v1(fixture::named(root, "Outline", PLAINROOT_UI_WIDGET_TREE), &occurrence) !=
          PLAINROOT_UI_RESULT_OK || occurrence != 42 ||
      !act("Preview", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION)) {
    std::cerr << "Expanded reusable code must reveal the correct instance ID in Blueprint\n";
    return 1;
  }
  const auto* views = fixture::named(root, "Application views", PLAINROOT_UI_WIDGET_DROPDOWN);
  if (!views || plainroot_ui_dropdown_set_value_v1(const_cast<plainroot_ui_widget*>(views), 1) !=
          PLAINROOT_UI_RESULT_OK || !fixture::layout(context.get(), 1366, 768) ||
      !fixture::named(root, "Workspace settings") || !act("Application settings", PLAINROOT_UI_WIDGET_BUTTON)) {
    std::cerr << "The application selector must switch the Designer to the selected page\n";
    return 1;
  }
  const auto* title = fixture::named(root, "Current view title", PLAINROOT_UI_WIDGET_TEXT_FIELD);
  auto* route_id = const_cast<plainroot_ui_widget*>(fixture::named(root, "Current view ID", PLAINROOT_UI_WIDGET_TEXT_FIELD));
  const auto picker = [&](std::string_view name) {
    return const_cast<plainroot_ui_widget*>(fixture::named(root, name, PLAINROOT_UI_WIDGET_DROPDOWN));
  };
  const auto check_choice = [&](std::string_view name, std::int32_t expected) {
    std::int32_t value = 0;
    std::uint32_t selected = 0;
    return plainroot_ui_dropdown_get_value_v1(picker(name), &value, &selected) == PLAINROOT_UI_RESULT_OK &&
        selected && value == expected;
  };
  const auto check_route = [&](std::string_view expected, std::int32_t group, std::int32_t icon) {
    const char* text = nullptr;
    std::uint32_t length = 0;
    return plainroot_ui_text_field_get_text_v1(route_id, &text, &length) == PLAINROOT_UI_RESULT_OK &&
        std::string_view(text, length) == expected && fixture::named(root, "Workspace settings") &&
        check_choice("Show as a tab in", group) && check_choice("Destination icon", icon);
  };
  if (plainroot_ui_widget_set_text_v1(route_id, "workspace", 9) != PLAINROOT_UI_RESULT_OK ||
      !act("Apply application settings") ||
      !fixture::named(root, "Use a unique view ID with lowercase letters, digits, or underscores.") ||
      read_design_file(project_path) != source ||
      plainroot_ui_widget_set_text_v1(route_id, "preferences", 11) != PLAINROOT_UI_RESULT_OK) {
    std::cerr << "Rejecting a duplicate route ID must preserve the selected view and saved project\n";
    return 1;
  }
  if (!title || plainroot_ui_widget_set_text_v1(const_cast<plainroot_ui_widget*>(title), "Preferences", 11) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_dropdown_set_value_v1(picker("Show as a tab in"), 0) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_dropdown_set_value_v1(picker("Destination icon"), PLAINROOT_UI_ICON_SETTINGS) != PLAINROOT_UI_RESULT_OK ||
      !act("Apply application settings") || !check_route("preferences", 0, PLAINROOT_UI_ICON_SETTINGS)) {
    std::cerr << "Renaming a route and editing its placement must keep the current page open\n";
    return 1;
  }
  // After undoing the only edit, Redo is the first available menu item.
  if (!undo() || !check_route("settings", 1, 0) ||
      !menu_command("Edit", {PLAINROOT_UI_KEY_HOME, PLAINROOT_UI_KEY_ENTER}) ||
      !check_route("preferences", 0, PLAINROOT_UI_ICON_SETTINGS)) {
    std::cerr << "Undo and Redo must restore the route ID and placement without changing the selected page\n";
    return 1;
  }
  if (!act("Use current page at startup") || !act("Close side sheet") || !save()) {
    std::cerr << "A renamed route must still be selectable as the startup page\n";
    return 1;
  }
  const auto project_contents = read_design_file(project_path);
  const auto project = project_contents ? decode_application(*project_contents) : std::nullopt;
  if (!project || project->initial_route != "preferences" || project->views[1].id != "preferences" ||
      project->views[1].title != "Preferences" || project->views[1].destination_icon != "settings" ||
      !project->views[1].tab_group.empty() || project->views.front().document.nodes[1].action != "route.preferences") {
    std::cerr << "The Designer must save the renamed route, title, and navigation action together\n";
    return 1;
  }
  ui.open(project_path);
  if (!fixture::layout(context.get(), 1366, 768) || !fixture::named(root, "Workspace settings")) return 1;

  auto unsupported_widget = *project_contents;
  const std::string_view known_kind = "\"text_field\"";
  const auto widget_kind = unsupported_widget.find(known_kind);
  if (widget_kind == std::string::npos) return 1;
  unsupported_widget.replace(widget_kind, known_kind.size(), "\"future_widget\"");
  const auto unsupported_path = (temporary.path / "unsupported.json").string();
  if (write_design_file(unsupported_path, unsupported_widget) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(unsupported_path);
  if (!fixture::layout(context.get(), 1366, 768) || !fixture::named(root, "Workspace settings") ||
      !fixture::named(root, "Widget 1 uses the unsupported type “future_widget”. View “workspace”.")) {
    std::cerr << "An unsupported widget should identify its view and preserve the open design\n";
    return 1;
  }

  constexpr std::string_view source_view = R"lua(return {
  api_version = 1,
  root = {
    type = "column", children = {
      { type = "label", text = "Imported title" },
      { type = "tab_bar", title = "Original tabs" },
    },
  },
})lua";
  const auto lua_path = (temporary.path / "sample.ui.lua").string();
  const auto report_visible = [&](std::string_view name) {
    const auto* report = fixture::named(root, "Import report");
    return report && fixture::named(report, name);
  };
  ui.resize(390);
  if (write_design_file(lua_path, source_view) != PLAINROOT_CORE_FS_OK ||
      !fixture::layout(context.get(), 390, 844) ||
      !ui.import_source(temporary.path.string(), "sample.ui.lua", ImportLanguage::lua) ||
      !fixture::layout(context.get(), 390, 844) ||
      !report_visible("Result 3 of 3") ||
      !report_visible("[tab_bar]\nPlaceholder\nThis widget type is outside the import subset.") ||
      !fixture::named(root, "Imported title", PLAINROOT_UI_WIDGET_LABEL) ||
      read_design_file(lua_path) != source_view) {
    std::cerr << "A scoped import should open the placeholder report and retain the source file\n";
    return 1;
  }
  if (write_design_file(lua_path, "-- External edits after import\n") != PLAINROOT_CORE_FS_OK ||
      !key(PLAINROOT_UI_KEY_ENTER, 390, 844) ||
      !report_visible("Line 6, column 7") || !report_visible("sample.ui.lua") ||
      !report_visible("{ type = \"tab_bar\", title = \"Original tabs\" }") ||
      !key(PLAINROOT_UI_KEY_ENTER, 390, 844) || !report_visible("View source") ||
      !key(PLAINROOT_UI_KEY_ESCAPE, 390, 844) || report_visible("View source")) {
    std::cerr << "Source review must jump to the captured range and support keyboard return and dismissal\n";
    return 1;
  }
  ui.resize(1366);
  if (!fixture::layout(context.get(), 1366, 768) ||
      !menu_command("File", {PLAINROOT_UI_KEY_END, PLAINROOT_UI_KEY_UP,
                              PLAINROOT_UI_KEY_UP, PLAINROOT_UI_KEY_ENTER}) ||
      !act("Previous result") || !report_visible("Result 2 of 3") ||
      !act("View source") || !report_visible("Line 5, column 7")) {
    std::cerr << "The report must reopen from File and navigate to another source result\n";
    return 1;
  }
  if (ui.import_source(temporary.path.string(), "../sample.ui.lua", ImportLanguage::lua) ||
      !report_visible("Line 5, column 7") ||
      !fixture::named(root, "Choose a readable .ui.lua view inside the selected project.")) {
    std::cerr << "A rejected import must leave the active design and report available\n";
    return 1;
  }

  if (cpp_import_available()) {
    constexpr std::string_view native_view = R"cpp(plainroot_ui_widget* create(plainroot_ui_context* context) {
  auto* root = plainroot_ui_padding_create_v1(context, 16, 16, 16, 16, 0);
  auto* row = plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_HORIZONTAL, 12, 0);
  auto* label = plainroot_ui_label_create_v1(context, "Static drawing and a time-driven view", 37,
                                            PLAINROOT_UI_COLOR_ON_SURFACE_V3, 1);
  auto* button = plainroot_ui_button_create_v1(context, "Pause animation", 15, 0, pause, nullptr);
  plainroot_ui_widget_add_child_v1(root, row);
  plainroot_ui_widget_add_child_v1(row, label);
  plainroot_ui_widget_add_child_v1(row, button);
  return root;
})cpp";
    auto native_context = fixture::create_context();
    if (!native_context) return 1;
    DesignerUi native_designer(native_context.get(), PLAINROOT_UI_TEXT_LTR);
    if (write_design_file((temporary.path / "sample.cpp").string(), native_view) != PLAINROOT_CORE_FS_OK ||
        !native_designer.build() ||
        !native_designer.import_source(temporary.path.string(), "sample.cpp", ImportLanguage::cpp) ||
        !fixture::layout(native_context.get(), 1366, 768)) {
      std::cerr << "A recovered flex weight must keep the phone-width preview usable\n";
      return 1;
    }
  }

  const auto structure_path = (temporary.path / "structure.json").string();
  const Document structure{{{1, Kind::label, "Original", {}, {}, false}}, 2};
  const auto structure_bytes = encode_document(structure);
  if (!structure_bytes || write_design_file(structure_path, *structure_bytes) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(structure_path);
  if (!fixture::layout(context.get(), 1366, 768) ||
      !duplicate() ||
      !fixture::named(root, "Widget duplicated.") || !save()) return 1;
  const auto duplicated_bytes = read_design_file(structure_path);
  const auto duplicated = duplicated_bytes ? decode_document(*duplicated_bytes) : std::nullopt;
  if (!duplicated || duplicated->nodes.size() != 2 || duplicated->nodes[0].id != 1 ||
      duplicated->nodes[1].label != "Original" || !undo() ||
      !wrap() ||
      !fixture::named(root, "Widget wrapped in a column.") || !save()) {
    std::cerr << "Duplicate and Wrap must work through the keyboard Edit menu\n";
    return 1;
  }
  const auto wrapped_bytes = read_design_file(structure_path);
  const auto wrapped = wrapped_bytes ? decode_document(*wrapped_bytes) : std::nullopt;
  if (!wrapped || wrapped->nodes.size() != 2 || wrapped->nodes[0].kind != Kind::column ||
      wrapped->nodes[1].id != 1 || wrapped->nodes[1].parent != wrapped->nodes[0].id) return 1;
  if (!outline_named("Original") || !fixture::named(root, "Column / Original", PLAINROOT_UI_WIDGET_LABEL))
    return 1;
  const auto* hierarchy = fixture::named(root, "Outline", PLAINROOT_UI_WIDGET_TREE);
  if (!fixture::activate(hierarchy, "Column", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS,
                         PLAINROOT_UI_WIDGET_TREE_ITEM) ||
      !key(PLAINROOT_UI_KEY_LEFT) || fixture::named(hierarchy, "Original", PLAINROOT_UI_WIDGET_TREE_ITEM) ||
      !fixture::named(root, "Column", PLAINROOT_UI_WIDGET_LABEL) ||
      !key(PLAINROOT_UI_KEY_RIGHT) || !key(PLAINROOT_UI_KEY_DOWN) || !key(PLAINROOT_UI_KEY_SPACE) ||
      !fixture::named(root, "Column / Original", PLAINROOT_UI_WIDGET_LABEL)) {
    std::cerr << "The outline must collapse, expand, and synchronize keyboard selection with the breadcrumb\n";
    return 1;
  }
  if (!undo() || !save()) return 1;
  const auto restored_bytes = read_design_file(structure_path);
  const auto restored = restored_bytes ? decode_document(*restored_bytes) : std::nullopt;
  if (!restored || restored->nodes != structure.nodes) return 1;

  const Document placement{{{1, Kind::column, "Origin", {}, {}, false},
                            {2, Kind::label, "Source", {}, {}, false, 1},
                            {3, Kind::column, "Destination", {}, {}, false}}, 4};
  const auto placement_bytes = encode_document(placement);
  if (!placement_bytes || write_design_file(structure_path, *placement_bytes) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(structure_path);
  if (!fixture::layout(context.get(), 1366, 768) || !outline_act("Source") ||
      !move() || !sheet("Move widget") || !key(PLAINROOT_UI_KEY_ENTER) ||
      !key(PLAINROOT_UI_KEY_ESCAPE) || !sheet("Move widget") ||
      !key(PLAINROOT_UI_KEY_ESCAPE) || sheet("Move widget") ||
      !move() || !key(PLAINROOT_UI_KEY_ENTER) || !key(PLAINROOT_UI_KEY_DOWN) ||
      !key(PLAINROOT_UI_KEY_DOWN) || !key(PLAINROOT_UI_KEY_DOWN) ||
      !key(PLAINROOT_UI_KEY_ENTER) || !key(PLAINROOT_UI_KEY_TAB) || !key(PLAINROOT_UI_KEY_ENTER) ||
      !fixture::named(root, "Widget moved.") ||
      !fixture::named(root, "Destination / Source", PLAINROOT_UI_WIDGET_LABEL) || !save()) {
    std::cerr << "The Move sheet must support keyboard cancel, placement, and selection by ID\n";
    return 1;
  }
  const auto move_bytes = read_design_file(structure_path);
  const auto moved_design = move_bytes ? decode_document(*move_bytes) : std::nullopt;
  const auto* moved_source = moved_design ? find_node(*moved_design, 2) : nullptr;
  auto* outline_scroll = const_cast<plainroot_ui_widget*>(
      fixture::named(root, "Outline", PLAINROOT_UI_WIDGET_SCROLL_AREA));
  if (!moved_source || moved_source->parent != 3 || !undo() ||
      !fixture::named(root, "Origin / Source", PLAINROOT_UI_WIDGET_LABEL) ||
      plainroot_ui_scroll_area_set_offset_v1(outline_scroll, 0, 24) != PLAINROOT_UI_RESULT_OK ||
      !fixture::layout(context.get(), 1366, 768) ||
      !drag(context.get(), outline_named("Source"), outline_named("Destination"), 0.5F,
            1366, 768, "Drop inside Destination.") ||
      plainroot_ui_scroll_area_set_offset_v1(outline_scroll, 0, 24) != PLAINROOT_UI_RESULT_OK ||
      !fixture::layout(context.get(), 1366, 768) ||
      !drag(context.get(), outline_named("Source"), outline_named("Origin"), 0.9F,
            1366, 768, "Drop after Origin.") ||
      plainroot_ui_scroll_area_set_offset_v1(outline_scroll, 0, 0) != PLAINROOT_UI_RESULT_OK ||
      !fixture::layout(context.get(), 1366, 768) ||
      !drag(context.get(), outline_named("Origin"), outline_named("Origin"), 0.30F,
            1366, 768, "This position cannot accept the widget.") ||
      !undo() || !fixture::named(root, "Destination / Source", PLAINROOT_UI_WIDGET_LABEL)) {
    std::cerr << "Pointer placement and undo must retain the same stable selection and reject invalid moves\n";
    return 1;
  }

  const ApplicationDesign with_instances{
      "org.plainroot.structure", "Structure", "1", "", "main",
      {{"main", "Main", ViewRole::page,
        {{{1, Kind::column, "Group", {}, {}, false},
          {2, Kind::label, "Body", {}, {}, false, 1}}, 3},
        {{10, "summary", 1, 2, {}}, {11, "summary", 0, 1, {}}}, {}},
       {"summary", "Summary", ViewRole::partial,
        {{{3, Kind::label, "Summary text", {}, {}, false}}, 4}, {}, {}}}, {}};
  const auto instance_bytes = encode_application(with_instances);
  if (!instance_bytes || write_design_file(structure_path, *instance_bytes) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(structure_path);
  if (!fixture::layout(context.get(), 1366, 768) ||
      !duplicate() ||
      !fixture::named(root, "Widget duplicated.") ||
      !wrap() ||
      !fixture::named(root, "Widget wrapped in a column.") || !save()) return 1;
  const auto saved_instances_bytes = read_design_file(structure_path);
  const auto saved_instances = saved_instances_bytes ? decode_application(*saved_instances_bytes) : std::nullopt;
  if (!saved_instances) return 1;
  const auto& page = saved_instances->views.front();
  if (page.instances.size() != 3 || page.instances[0].parent != 1 || page.instances[0].before != 2 ||
      page.instances[1].before != find_node(page.document, 1)->parent ||
      page.instances[2].parent == 1 || page.instances[2].before == 2 ||
      find_node(page.document, page.instances[2].before)->parent != page.instances[2].parent) {
    std::cerr << "Structural edits must preserve and remap reusable view placements\n";
    return 1;
  }

  if (write_design_file(structure_path, *empty) != PLAINROOT_CORE_FS_OK) return 1;
  ui.open(structure_path);
  if (!fixture::layout(context.get(), 1366, 768) ||
      !palette_act("Workspace tree") || !palette_act("Editor pane") || !palette_act("Canvas") ||
      !act("Preview", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION)) return 1;
  const auto* builtins = fixture::named(root, "Rendered design");
  const auto* tree = fixture::named(builtins, "Workspace tree", PLAINROOT_UI_WIDGET_TREE);
  const auto* editor = fixture::named(builtins, "Editor pane", PLAINROOT_UI_WIDGET_TEXT_AREA);
  const auto* diagram = fixture::named(builtins, "Canvas", PLAINROOT_UI_WIDGET_IMAGE);
  plainroot_ui_accessibility_info_v1 diagram_info{};
  diagram_info.struct_size = sizeof(diagram_info);
  std::unique_ptr<plainroot_render_command_list_v2, decltype(&plainroot_render_command_list_v2_destroy)>
      builtin_commands(plainroot_render_command_list_v2_create(), plainroot_render_command_list_v2_destroy);
  if (!tree || fixture::named(tree, "main.cpp") ||
      !fixture::activate(tree, "src", PLAINROOT_UI_ACCESSIBILITY_ACTION_EXPAND, PLAINROOT_UI_WIDGET_TREE_ITEM) ||
      !fixture::layout(context.get(), 1366, 768) || !fixture::named(tree, "main.cpp")) {
    std::cerr << "The built-in Tree preview must load its sample children when expanded (tree="
              << bool(tree) << ")\n";
    return 1;
  }
  if (!editor || !fixture::activate(builtins, "Editor pane", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS,
                                     PLAINROOT_UI_WIDGET_TEXT_AREA) ||
      !fixture::layout(context.get(), 1366, 768)) {
    std::cerr << "The built-in Editor preview must take focus (editor=" << bool(editor) << ")\n";
    return 1;
  }
  const auto accessible = plainroot_ui_widget_accessibility_v1(diagram, &diagram_info);
  const auto emitted = plainroot_ui_context_emit_v1(context.get(), builtin_commands.get());
  if (accessible != PLAINROOT_UI_RESULT_OK || !diagram_info.description_utf8 ||
      !(diagram_info.state & PLAINROOT_UI_WIDGET_STATE_ENABLED) ||
      !builtin_commands || emitted != PLAINROOT_UI_RESULT_OK) {
    std::cerr << "The built-in Canvas must emit its rendering with an accessible description\n";
    std::cerr << "Accessibility result " << accessible << ", description " << diagram_info.description_length
              << ", emit result " << emitted << ", diagram " << bool(diagram) << '\n';
    return 1;
  }
  const auto drawing = widget_bounds(diagram);
  bool drawn = false;
  for (std::size_t index = 0; index < plainroot_render_command_list_v2_count(builtin_commands.get()); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    if (!plainroot_render_command_list_v2_get(builtin_commands.get(), index, &command)) return 1;
    drawn |= command.base.type == PLAINROOT_RENDER_COMMAND_RECTANGLE &&
        std::abs(command.base.width - drawing.width * .24F) < .1F &&
        std::abs(command.base.height - drawing.height * .4F) < .1F;
  }
  if (!drawn || !outline_act("Editor pane") || !act("Inspect selection") ||
      !set_property("Sample editor text", PLAINROOT_UI_WIDGET_TEXT_AREA, "Preview only\nTwo lines") ||
      !act("Apply properties") || !act("Close side sheet")) {
    std::cerr << "Canvas must draw and the Editor's sample text must be editable\n";
    return 1;
  }
  if (!outline_act("Canvas") || !act("Inspect selection") ||
      !fixture::activate(root, "Slot preview", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS,
                         PLAINROOT_UI_WIDGET_DROPDOWN) ||
      !key(PLAINROOT_UI_KEY_ENTER) || !key(PLAINROOT_UI_KEY_UP) || !key(PLAINROOT_UI_KEY_ENTER) ||
      !set_property("Sample editor text", PLAINROOT_UI_WIDGET_TEXT_AREA, "Temporary sample") ||
      !act("Apply properties") || !act("Close side sheet") ||
      !fixture::named(fixture::named(root, "Rendered design"), "Canvas", PLAINROOT_UI_WIDGET_TEXT_AREA) ||
      !undo() || !fixture::named(fixture::named(root, "Rendered design"), "Canvas", PLAINROOT_UI_WIDGET_IMAGE) ||
      !save()) {
    std::cerr << "Changing a slot preview through the inspector must keep its label and support undo\n";
    return 1;
  }
  auto adapter_bytes = read_design_file(structure_path);
  auto adapter_design = adapter_bytes ? decode_document(*adapter_bytes) : std::nullopt;
  if (!adapter_design || adapter_design->nodes.size() != 3 ||
      adapter_design->nodes[0].slot_preview != SlotPreview::workspace_tree ||
      adapter_design->nodes[1].slot_preview != SlotPreview::editor ||
      adapter_design->nodes[1].slot_sample != "Preview only\nTwo lines" ||
      adapter_design->nodes[2].slot_preview != SlotPreview::canvas ||
      adapter_design->nodes[2].value != "canvas_3" ||
      encode_document(*adapter_design) != adapter_bytes) return 1;
  const auto with_previews = generate_views(*adapter_design);
  auto invalid = *adapter_design;
  invalid.nodes.front().slot_sample = "Only an Editor accepts sample text";
  auto invalid_wire = *adapter_bytes;
  const auto token = invalid_wire.find("\"preview\": \"workspace_tree\"");
  if (token == std::string::npos) return 1;
  invalid_wire.replace(token, std::string_view("\"preview\": \"workspace_tree\"").size(),
                       "\"preview\": \"unregistered_adapter\"");
  if (encode_document(invalid) || decode_document(invalid_wire)) {
    std::cerr << "The schema must reject unknown adapters and sample text on a Tree\n";
    return 1;
  }
  for (auto& node : adapter_design->nodes) {
    node.slot_preview = SlotPreview::empty;
    node.slot_sample.clear();
  }
  const auto without_previews = generate_views(*adapter_design);
  if (!with_previews || !without_previews || with_previews->cpp != without_previews->cpp ||
      with_previews->lua != without_previews->lua) {
    std::cerr << "Built-in previews and sample data must preserve the same named slot contract in both targets\n";
    return 1;
  }
}
