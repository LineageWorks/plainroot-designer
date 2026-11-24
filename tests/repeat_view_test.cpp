#include "repeat_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>
#include <span>
#include <string>

namespace {

using Row = plainroot_toolkit_model_item_v1;
using Collection = plainroot_toolkit_model_collection_v1;
using Value = plainroot_toolkit_model_value_v1;
constexpr auto text_type = PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT;
constexpr std::array fields{
    plainroot_toolkit_model_field_definition_v1{sizeof(plainroot_toolkit_model_field_definition_v1),
        "selected", 8, PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL},
    plainroot_toolkit_model_field_definition_v1{sizeof(plainroot_toolkit_model_field_definition_v1),
        "title", 5, text_type},
};

Value text(std::string_view value) {
  Value descriptor{sizeof(Value), text_type, {}};
  descriptor.value.text = {value.data(), static_cast<uint32_t>(value.size())};
  return descriptor;
}

struct Item {
  std::string id;
  std::array<Value, 2> values{};

  Item(std::string key, std::string_view title, bool selected = false) : id(std::move(key)) {
    values[0] = {sizeof(Value), PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL, {}};
    values[0].value.boolean = selected;
    values[1] = text(title);
  }

  Row view() const { return {sizeof(Row), text(id), values.data(), values.size()}; }
};

Collection snapshot(std::span<const Row> rows) {
  return {sizeof(Collection), "tasks", 5, text_type, fields.data(), fields.size(),
          rows.data(), static_cast<uint32_t>(rows.size())};
}

struct Events {
  std::string action;
  std::string key;
  unsigned count = 0;

  void dispatch(std::string_view name, std::string_view id) {
    action = name;
    key = id;
    ++count;
  }
};

const plainroot_ui_widget* child(const plainroot_ui_widget* root, size_t index) {
  const plainroot_ui_widget* result = nullptr;
  return plainroot_ui_widget_accessibility_child_at_v1(root, index, &result) == PLAINROOT_UI_RESULT_OK
      ? result : nullptr;
}

bool state(const plainroot_ui_widget* widget, uint32_t flag) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK && (info.state & flag) != 0;
}

bool focus(const plainroot_ui_widget* widget) {
  return plainroot_ui_widget_accessibility_perform_action_v1(
      const_cast<plainroot_ui_widget*>(widget), PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) == PLAINROOT_UI_RESULT_OK;
}

bool key(plainroot_ui_context* context, uint32_t value) {
  for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    plainroot_ui_event_v1 event{};
    event.struct_size = sizeof(event);
    event.type = type;
    event.key = value;
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK) return false;
  }
  return true;
}

bool check(bool passed, std::string_view description) {
  if (!passed) std::cerr << description << '\n';
  return passed;
}

template<class Root, class Apply>
bool exercise(plainroot_ui_context* context, Root root, Apply apply, const Events& events) {
  constexpr auto checked = PLAINROOT_UI_WIDGET_STATE_CHECKED;
  constexpr auto focused = PLAINROOT_UI_WIDGET_STATE_FOCUSED;
  Item first("alpha", "Alpha"), second("beta", "Beta"), third("gamma", "Gamma");
  const std::array initial{first.view(), second.view(), third.view()};
  const auto row = [&](size_t index) { return child(child(root(), 0), index); };
  const auto selected = [&](size_t index) { return fixture::named(row(index), "Selected", PLAINROOT_UI_WIDGET_CHECKBOX); };
  if (!check(!row(0) && apply(initial) && fixture::layout(context, 390, 844), "Mount the repeat snapshot")) return false;
  const auto* second_row = row(1);
  const auto* pin = selected(1);
  if (!check(fixture::named(second_row, "Beta", PLAINROOT_UI_WIDGET_LABEL) &&
      !state(pin, checked) && focus(pin) && key(context, PLAINROOT_UI_KEY_SPACE) &&
      state(pin, checked) && events.action == "items.select" && events.key == "beta" && events.count == 1,
      "Dispatch keyed selection and render the bound title")) return false;
  const std::array reordered{second.view(), first.view(), third.view()};
  if (!check(apply(reordered) && row(0) == second_row && selected(0) == pin &&
      state(pin, checked) && state(pin, focused), "Preserve row identity, local selection, and focus across reorder"))
    return false;
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v1(context, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto& [width, height] : {std::pair{390, 844}, {768, 1024}, {1366, 768}})
      if (!fixture::layout(context, width, height) || !state(pin, focused)) return false;
  }
  // This storage belongs to the host. Row callbacks keep their own item key.
  second.id[0] = 'z';
  if (!check(key(context, PLAINROOT_UI_KEY_TAB) && state(fixture::named(row(0), "Open"), focused) &&
      key(context, PLAINROOT_UI_KEY_ENTER) && events.action == "items.open" && events.key == "beta" &&
      events.count == 2, "Dispatch a copied key from the same row after reordering")) return false;
  Item edited("beta", "Beta updated", true);
  const std::array changed{edited.view(), first.view(), third.view()};
  if (!check(apply(changed) && row(0) != second_row && fixture::named(row(0), "Beta updated") &&
      state(selected(0), focused) && state(selected(0), checked), "Use host selection and focus the changed key"))
    return false;
  const auto* before_invalid = row(0);
  const std::array duplicates{edited.view(), edited.view()};
  if (!check(!apply(duplicates) && row(0) == before_invalid && state(selected(0), focused),
      "Reject duplicate keys without disturbing rows or keyboard focus")) return false;
  const std::array removed{first.view(), third.view()};
  return check(apply(removed) && state(selected(0), focused) &&
      focus(selected(1)) && apply(std::span(removed).first(1)) && state(selected(0), focused) &&
      apply({}) && !row(0) && state(fixture::named(root(), "After list"), focused),
      "Recover focus through next row, previous row, and following control");
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en", rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

bool run_cpp(bool rtl) {
  Events events;
  plainroot_generated_view::Host host{};
  host.data = &events;
  host.row_action = [](void* data, std::string_view action, const Value& id) {
    if (id.value_type == text_type)
      static_cast<Events*>(data)->dispatch(action, {id.value.text.data, id.value.text.size});
  };
  auto context = context_for(rtl);
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), [root] { return root; }, [&](std::span<const Row> rows) {
        return plainroot_generated_view::set_repeat_collection(host, "repeat_1", snapshot(rows)) == PLAINROOT_TOOLKIT_RESULT_OK;
      }, events);
}

#ifdef TEST_LUA_EXPORT
constexpr plainroot_toolkit_lua_action_argument_definition_v1 item_key{
    sizeof(item_key), "item_key", 8, PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_TEXT};
constexpr std::array actions{
    plainroot_toolkit_lua_action_definition_v1{sizeof(plainroot_toolkit_lua_action_definition_v1),
        "items.select", 12, &item_key, 1},
    plainroot_toolkit_lua_action_definition_v1{sizeof(plainroot_toolkit_lua_action_definition_v1),
        "items.open", 10, &item_key, 1},
    plainroot_toolkit_lua_action_definition_v1{sizeof(plainroot_toolkit_lua_action_definition_v1),
        "workspace.after", 15, nullptr, 0},
};

bool validate_bundle(const char* manifest_path, const char* view_path) {
  auto context = context_for(false);
  plainroot_toolkit_lua_application_manifest* manifest = nullptr;
  std::array<char, 512> error{};
  if (!context || plainroot_toolkit_lua_application_manifest_load_v1(
        manifest_path, nullptr, &manifest, error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.action_definitions = actions.data();
  options.action_definition_count = actions.size();
  options.action_event = [](void*, const plainroot_toolkit_lua_action_event_v1*) {};
  const plainroot_toolkit_lua_manifest_view_source_v1 source{sizeof(source), "workspace", 9, view_path, &options};
  const bool passed = plainroot_toolkit_lua_application_manifest_validate_views_v1(
      manifest, context.get(), &source, 1, error.data(), error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  if (!passed) std::cerr << error.data() << '\n';
  plainroot_toolkit_lua_application_manifest_release_v1(manifest);
  return passed;
}

bool run_lua(const char* path, bool rtl) {
  auto context = context_for(rtl);
  auto* parent = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!parent || plainroot_ui_context_set_root_v1(context.get(), parent) != PLAINROOT_UI_RESULT_OK) return false;
  Events events;
  const auto initial = snapshot({});
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.action_definitions = actions.data();
  options.action_definition_count = actions.size();
  options.model_collections = &initial;
  options.model_collection_count = 1;
  options.user_data = &events;
  options.action_event = [](void* data, const plainroot_toolkit_lua_action_event_v1* event) {
    if (event->argument_count != 1) return;
    const auto& argument = event->arguments[0];
    if (argument.value_type == PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_TEXT &&
        std::string_view(argument.name_utf8, argument.name_length) == "item_key")
      static_cast<Events*>(data)->dispatch({event->action_id_utf8, event->action_id_length},
          {argument.value.text.data, argument.value.text.size});
  };
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), parent, path, &options, &view, error.data(), error.size()) !=
      PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const bool passed = exercise(context.get(), [view] { return plainroot_toolkit_lua_view_get_root_v1(view); },
      [view](std::span<const Row> rows) {
        const auto value = snapshot(rows);
        return plainroot_toolkit_lua_view_set_collection_v1(view, &value, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK;
      }, events);
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
#ifdef TEST_LUA_EXPORT
  if (argc == 4 && std::string_view(argv[1]) == "--manifest")
    return validate_bundle(argv[2], argv[3]) ? 0 : 1;
#endif
  for (const bool rtl : {false, true}) {
    if (!check(run_cpp(rtl), "C++ repeat fixture failed")) return 1;
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !check(run_lua(argv[1], rtl), "Lua repeat fixture failed")) return 1;
#else
    (void)argc;
    (void)argv;
#endif
  }
}
