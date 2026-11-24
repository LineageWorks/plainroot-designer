#include "content_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/render/render.h>
#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <vector>

namespace {
constexpr std::string_view paragraph_text =
    "A compact workspace should keep long instructions readable. This paragraph wraps at the phone "
    "width and keeps the full text available as the window grows.";
constexpr std::string_view initial = "First\nLine";
constexpr std::string_view updated = "First\nLineé";

struct Binding {
  std::string id;
  std::string value;
  std::string translated;
  std::string number_id;
  std::string action_id;
  std::string boolean_id;
  double number = 0;
  unsigned edits = 0;
  unsigned selections = 0;
  unsigned actions = 0;
  unsigned toggles = 0;
  bool checked = false;
  bool paragraph = false;
  bool placeholder = false;
  bool option = false;

  void edit(std::string_view binding, std::string_view text) {
    id = binding;
    value = text;
    ++edits;
  }

  void select(std::string_view binding, double value) {
    number_id = binding;
    number = value;
    ++selections;
  }

  void activate(std::string_view action) {
    action_id = action;
    ++actions;
  }

  void toggle(std::string_view binding, bool value) {
    boolean_id = binding;
    checked = value;
    ++toggles;
  }

  std::string_view translate(std::string_view text, std::string_view context) {
    if (context == "Designer paragraph 1") paragraph = text == paragraph_text;
    if (context == "Designer placeholder 2") placeholder = text == "Add notes";
    if (context == "Designer option 3:-7") option = text == "Remote project";
    translated = text;
    return translated;
  }
};

plainroot_ui_rect_v1 bounds_of(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  if (plainroot_ui_widget_bounds_v1(widget, &bounds) != PLAINROOT_UI_RESULT_OK) return {};
  return bounds;
}

const plainroot_ui_widget* container_with(const plainroot_ui_widget* root,
                                          uint32_t role, std::string_view content) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(root, &info) == PLAINROOT_UI_RESULT_OK &&
      info.role == role && fixture::named(root, content))
    return root;
  std::size_t count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(root, &count) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  for (std::size_t index = 0; index < count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(root, index, &child) == PLAINROOT_UI_RESULT_OK)
      if (const auto* container = container_with(child, role, content)) return container;
  }
  return nullptr;
}

void collect_dividers(const plainroot_ui_widget* root, std::vector<const plainroot_ui_widget*>& matches) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(root, &info) == PLAINROOT_UI_RESULT_OK &&
      info.role == PLAINROOT_UI_WIDGET_DIVIDER)
    matches.push_back(root);
  size_t count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(root, &count) != PLAINROOT_UI_RESULT_OK) return;
  for (size_t index = 0; index < count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(root, index, &child) == PLAINROOT_UI_RESULT_OK)
      collect_dividers(child, matches);
  }
}

bool has_accent(const plainroot::render::CommandListV2& commands, plainroot_ui_rect_v1 bounds,
                const plainroot_ui_theme_v5& theme, uint32_t role, bool rtl) {
  float rgba[4]{};
  if (plainroot_ui_theme_color_v5(&theme, role, rgba) != PLAINROOT_UI_RESULT_OK) return false;
  for (size_t index = 0; index < commands.size(); ++index) {
    plainroot::render::CommandV2 command{};
    if (!commands.get(index, &command)) return false;
    const auto& rect = command.base;
    if (rect.type == PLAINROOT_RENDER_COMMAND_RECTANGLE && rect.y == bounds.y &&
        rect.height == bounds.height && rect.width > 0 && rect.width < bounds.width &&
        std::equal(std::begin(rgba), std::end(rgba), rect.color)) {
      const float leading = rtl ? bounds.x + bounds.width : bounds.x;
      const float accent_edge = rtl ? rect.x + rect.width : rect.x;
      if (std::abs(leading - accent_edge) < 0.01F) return true;
    }
  }
  return false;
}

bool exercise_checkbox(plainroot_ui_context* context, const plainroot_ui_widget* root,
                       const Binding& events) {
  const auto* checkbox = fixture::named(root, "Share draft", PLAINROOT_UI_WIDGET_CHECKBOX);
  uint32_t checked = 0;
  if (!checkbox || plainroot_ui_checkbox_get_checked_v1(checkbox, &checked) !=
          PLAINROOT_UI_RESULT_OK || checked != 1 ||
      !fixture::activate(root, "Share draft", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS,
                         PLAINROOT_UI_WIDGET_CHECKBOX))
    return false;
  const auto toggle_to = [&](uint32_t expected) {
    const auto before = events.toggles;
    for (const std::uint32_t type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
      const plainroot_ui_event_v1 input{sizeof(input), type, PLAINROOT_UI_KEY_SPACE, 0, 0, 0};
      if (plainroot_ui_context_handle_event_v1(context, &input) != PLAINROOT_UI_RESULT_OK) return false;
    }
    return plainroot_ui_checkbox_get_checked_v1(checkbox, &checked) == PLAINROOT_UI_RESULT_OK &&
        checked == expected && events.checked == (expected != 0) &&
        events.boolean_id == "value_10" && events.toggles == before + 1;
  };
  return toggle_to(0) && toggle_to(1);
}

bool has_button_face(const plainroot::render::CommandListV2& commands, plainroot_ui_rect_v1 bounds) {
  for (std::size_t index = 0; index < commands.size(); ++index) {
    plainroot::render::CommandV2 command{};
    if (commands.get(index, &command) && command.base.type == PLAINROOT_RENDER_COMMAND_RECTANGLE &&
        command.base.x == bounds.x && command.base.y == bounds.y &&
        command.base.width == bounds.width && command.base.height == bounds.height)
      return true;
  }
  return false;
}

std::string_view text(const plainroot_ui_widget* widget) {
  const char* bytes = nullptr;
  std::uint32_t size = 0;
  if (plainroot_ui_text_field_get_text_v1(widget, &bytes, &size) != PLAINROOT_UI_RESULT_OK || !bytes)
    return {};
  return {bytes, size};
}

bool exercise_dropdown(plainroot_ui_context* context, const plainroot_ui_widget* root, const Binding& events) {
  const auto* dropdown = fixture::named(root, "Project source", PLAINROOT_UI_WIDGET_DROPDOWN);
  const auto selected = [&](std::int32_t expected) {
    std::int32_t value = 0;
    std::uint32_t present = 0;
    return plainroot_ui_dropdown_get_value_v1(dropdown, &value, &present) == PLAINROOT_UI_RESULT_OK &&
        present && value == expected;
  };
  const auto expanded = [&](std::uint32_t expected) {
    std::uint32_t open = 0;
    return plainroot_ui_dropdown_get_open_v1(dropdown, &open) == PLAINROOT_UI_RESULT_OK && open == expected;
  };
  const auto key = [&](std::uint32_t code) {
    for (const std::uint32_t type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
      const plainroot_ui_event_v1 input{sizeof(input), type, code, 0, 0, 0};
      if (plainroot_ui_context_handle_event_v1(context, &input) != PLAINROOT_UI_RESULT_OK) return false;
    }
    return fixture::layout(context, 390, 844);
  };
  const bool passed = fixture::layout(context, 390, 844) && selected(11) && events.option &&
      events.selections == 0 && fixture::activate(root, "Project source",
          PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, PLAINROOT_UI_WIDGET_DROPDOWN) &&
      key(PLAINROOT_UI_KEY_ENTER) && expanded(1) && key(PLAINROOT_UI_KEY_DOWN) &&
      key(PLAINROOT_UI_KEY_ESCAPE) && expanded(0) && selected(11) && events.selections == 0 &&
      key(PLAINROOT_UI_KEY_ENTER) && key(PLAINROOT_UI_KEY_DOWN) && key(PLAINROOT_UI_KEY_ENTER) &&
      expanded(0) && selected(-7) && events.number_id == "value_3" && events.number == -7 &&
      events.selections == 1;
  if (!passed) std::cerr << "The dropdown did not preserve option order, selection, and binding events\n";
  return passed;
}

bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root,
              const Binding& events, std::uint32_t direction) {
  constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
  auto* field = const_cast<plainroot_ui_widget*>(fixture::named(root, "Notes", PLAINROOT_UI_WIDGET_TEXT_AREA));
  const auto* paragraph = fixture::named(root, paragraph_text, PLAINROOT_UI_WIDGET_RICH_TEXT);
  const auto* heading = fixture::named(root, "Workspace", PLAINROOT_UI_WIDGET_LABEL);
  const auto* caption = fixture::named(root, "Workspace status", PLAINROOT_UI_WIDGET_LABEL);
  const auto* primary = fixture::named(root, "Save draft", PLAINROOT_UI_WIDGET_BUTTON);
  const auto* secondary = fixture::named(root, "Discard draft", PLAINROOT_UI_WIDGET_BUTTON);
  const auto* sharing = container_with(root, PLAINROOT_UI_WIDGET_CARD, "Share draft");
  const auto* feedback = container_with(root, PLAINROOT_UI_WIDGET_CARD, "Feedback");
  const auto* status = container_with(root, PLAINROOT_UI_WIDGET_CARD, "Status");
  const auto* warning = container_with(root, PLAINROOT_UI_WIDGET_CALLOUT, paragraph_text);
  const auto* info = container_with(root, PLAINROOT_UI_WIDGET_CALLOUT, "Info");
  const auto* success = container_with(root, PLAINROOT_UI_WIDGET_CALLOUT, "Saved");
  const auto* error = container_with(root, PLAINROOT_UI_WIDGET_CALLOUT, "Error");
  std::vector<const plainroot_ui_widget*> dividers;
  collect_dividers(root, dividers);
  if (!field || !paragraph || !heading || !caption || !primary || !secondary ||
      !sharing || !feedback || !status || !warning || !info || !success || !error || dividers.size() != 2 ||
      text(field) != initial || !events.paragraph || !events.placeholder) {
    std::cerr << "Missing authored content, text area, or localization context\n";
    return false;
  }
  for (const auto& [card, expected] : {std::pair{sharing, PLAINROOT_UI_CARD_OUTLINED},
           std::pair{feedback, PLAINROOT_UI_CARD_ELEVATED}, std::pair{status, PLAINROOT_UI_CARD_FILLED}}) {
    uint32_t variant = 0;
    if (plainroot_ui_card_get_variant_v1(card, &variant) != PLAINROOT_UI_RESULT_OK ||
        variant != expected)
      return false;
  }
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v5 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v5(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v5(context, &theme) != PLAINROOT_UI_RESULT_OK)
      return false;
    std::array<float, sizes.size()> heights{};
    for (std::size_t index = 0; index < sizes.size(); ++index) {
      const auto [width, view_height] = sizes[index];
      plainroot::render::CommandListV2 commands;
      if (!fixture::layout(context, width, view_height) || bounds_of(field).height < 60 ||
          !commands.valid() || plainroot_ui_context_emit_v1(context, commands.native_handle()) !=
              PLAINROOT_UI_RESULT_OK || commands.size() == 0)
        return false;
      if (bounds_of(heading).height <= bounds_of(caption).height * 2 ||
          !has_button_face(commands, bounds_of(primary)) || has_button_face(commands, bounds_of(secondary))) {
        std::cerr << "The generated label sizes and filled and text button faces must differ\n";
        return false;
      }
      if (bounds_of(sharing).width <= bounds_of(feedback).width ||
          bounds_of(feedback).height <= 0 || bounds_of(status).height <= 0 ||
          !exercise_checkbox(context, root, events))
        return false;
      const auto horizontal = bounds_of(dividers[0]);
      const auto vertical = bounds_of(dividers[1]);
      if (horizontal.width <= 1.0F || horizontal.height != 1.0F ||
          vertical.width != 1.0F || vertical.height <= 1.0F) {
        std::cerr << "The generated dividers must occupy their authored axes\n";
        return false;
      }
      for (const auto& [callout, color] : {std::pair{warning, uint32_t{PLAINROOT_UI_COLOR_WARNING_V5}},
               std::pair{info, uint32_t{PLAINROOT_UI_COLOR_INFO_V5}},
               std::pair{success, uint32_t{PLAINROOT_UI_COLOR_SUCCESS_V5}},
               std::pair{error, uint32_t{PLAINROOT_UI_COLOR_ERROR_V3}}}) {
        if (!has_accent(commands, bounds_of(callout), theme, color, direction == PLAINROOT_UI_TEXT_RTL)) {
          std::cerr << "The generated callout did not render its tone at the inline start\n";
          return false;
        }
      }
      heights[index] = bounds_of(paragraph).height;
    }
    if (heights.front() <= heights.back() || heights.back() <= 0) {
      std::cerr << "The authored paragraph did not reflow at phone width\n";
      return false;
    }
  }

  if (!fixture::activate(root, "Discard draft", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS,
                         PLAINROOT_UI_WIDGET_BUTTON)) return false;
  for (const std::uint32_t type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    const plainroot_ui_event_v1 input{sizeof(input), type, PLAINROOT_UI_KEY_ENTER, 0, 0, 0};
    if (plainroot_ui_context_handle_event_v1(context, &input) != PLAINROOT_UI_RESULT_OK) return false;
  }
  if (events.actions != 1 || events.action_id != "draft.discard") return false;

  if (!fixture::activate(root, "Notes", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, PLAINROOT_UI_WIDGET_TEXT_AREA) ||
      plainroot_ui_text_area_set_selection_v1(field, initial.size(), initial.size()) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_context_insert_text_v1(context, "é", 2) != PLAINROOT_UI_RESULT_OK ||
      text(field) != updated || events.id != "value_2" || events.value != updated || events.edits != 1) {
    std::cerr << "The text area did not dispatch the expected UTF-8 binding edit\n";
    return false;
  }
  (void)plainroot_ui_context_insert_text_v1(context, "x", 1);
  return text(field) == updated && events.edits == 1 && exercise_dropdown(context, root, events);
}

bool test_cpp(const char* language, std::uint32_t direction) {
  Binding events;
  plainroot_generated_view::Host host{};
  host.data = &events;
  host.translate = [](void* data, std::string_view text, std::string_view context) {
    return static_cast<Binding*>(data)->translate(text, context);
  };
  host.text_changed = [](void* data, std::string_view binding, std::string_view text) {
    static_cast<Binding*>(data)->edit(binding, text);
  };
  host.number_changed = [](void* data, std::string_view binding, double value) {
    static_cast<Binding*>(data)->select(binding, value);
  };
  host.toggle_changed = [](void* data, std::string_view binding, bool value) {
    static_cast<Binding*>(data)->toggle(binding, value);
  };
  host.action = [](void* data, std::string_view action) {
    static_cast<Binding*>(data)->activate(action);
  };
  fixture::Context context(plainroot::designer::create_context(language, direction), plainroot_ui_context_destroy);
  if (!context) return false;
  auto* root = plainroot_generated_view::create(context.get(), host);
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, events, direction);
}

#ifdef TEST_LUA_EXPORT
bool test_lua(const char* path, const char* language, std::uint32_t direction) {
  Binding events;
  fixture::Context context(plainroot::designer::create_context(language, direction), plainroot_ui_context_destroy);
  if (!context) return false;
  auto* root = plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.user_data = &events;
  options.action = [](void* data, const char* action, std::uint32_t size) {
    static_cast<Binding*>(data)->activate({action, size});
  };
  options.translate = [](void* data, const char* message, std::uint32_t message_size,
                         const char* key, std::uint32_t key_size, std::uint32_t* size) {
    const auto value = static_cast<Binding*>(data)->translate({message, message_size}, {key, key_size});
    *size = value.size();
    return value.data();
  };
  std::array<char, 512> error{};
  plainroot_toolkit_lua_view* view = nullptr;
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options, &view, error.data(),
        error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const auto changed = [](void* data, const char* binding, std::uint32_t id_size,
                          const char* text, std::uint32_t text_size) {
    static_cast<Binding*>(data)->edit({binding, id_size}, {text, text_size});
  };
  const auto selected = [](void* data, const char* binding, std::uint32_t id_size, double value) {
    static_cast<Binding*>(data)->select({binding, id_size}, value);
  };
  const auto toggled = [](void* data, const char* binding, std::uint32_t id_size, uint32_t value) {
    static_cast<Binding*>(data)->toggle({binding, id_size}, value != 0);
  };
  const bool passed = plainroot_toolkit_lua_view_set_string_changed_v1(view, changed, &events, error.data(),
      error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
      plainroot_toolkit_lua_view_set_number_changed_v1(view, selected, &events, error.data(), error.size()) ==
          PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
      plainroot_toolkit_lua_view_set_boolean_changed_v1(view, toggled, &events, error.data(), error.size()) ==
          PLAINROOT_TOOLKIT_LUA_RESULT_OK && exercise(context.get(), root, events, direction);
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const auto& [language, direction] : {std::pair{"en", PLAINROOT_UI_TEXT_LTR}, {"ar", PLAINROOT_UI_TEXT_RTL},
           {"he", PLAINROOT_UI_TEXT_RTL}}) {
    if (!test_cpp(language, direction)) {
      std::cerr << "C++ content fixture failed for " << language << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !test_lua(argv[1], language, direction)) {
      std::cerr << "Lua content fixture failed for " << language << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
