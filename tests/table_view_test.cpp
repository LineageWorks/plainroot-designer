#include "table_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>
#include <string_view>

namespace {

constexpr std::string_view long_title =
    "src/features/project_documents/keyboard_navigation_and_workspace_layout/preferences.local.json";
constexpr std::array fields{
    plainroot_toolkit_model_field_definition_v1{sizeof(plainroot_toolkit_model_field_definition_v1),
        "status", 6, PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT},
    plainroot_toolkit_model_field_definition_v1{sizeof(plainroot_toolkit_model_field_definition_v1),
        "title", 5, PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT},
    plainroot_toolkit_model_field_definition_v1{sizeof(plainroot_toolkit_model_field_definition_v1),
        "owner", 5, PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT},
};

plainroot_toolkit_model_value_v1 text(std::string_view value) {
  plainroot_toolkit_model_value_v1 result{};
  result.struct_size = sizeof(result);
  result.value_type = PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT;
  result.value.text = {value.data(), static_cast<uint32_t>(value.size())};
  return result;
}

plainroot_toolkit_model_item_v1 item(uint64_t key, const plainroot_toolkit_model_value_v1* cells) {
  plainroot_toolkit_model_item_v1 result{};
  result.struct_size = sizeof(result);
  result.key.struct_size = sizeof(result.key);
  result.key.value_type = PLAINROOT_TOOLKIT_MODEL_VALUE_U64;
  result.key.value.u64 = key;
  result.fields = cells;
  result.field_count = fields.size();
  return result;
}

plainroot_toolkit_model_collection_v1 snapshot(const plainroot_toolkit_model_item_v1* rows, uint32_t count) {
  return {sizeof(plainroot_toolkit_model_collection_v1), "files", 5, PLAINROOT_TOOLKIT_MODEL_VALUE_U64,
      fields.data(), fields.size(), rows, count};
}

std::string_view translate(std::string_view value, std::string_view context, bool rtl) {
  if (rtl && context == "Designer table column 1:title") return "الملف";
  if (rtl && context == "Designer table column 1:owner") return "المالك";
  return value;
}

bool check_contents(const plainroot_ui_widget* root, const plainroot_toolkit_model_collection_v1& input, bool rtl) {
  const auto* widget = fixture::named(root, "Project files", PLAINROOT_UI_WIDGET_TABLE);
  uint32_t columns = 0, rows = 0;
  if (plainroot_ui_table_get_dimensions_v1(widget, &columns, &rows) != PLAINROOT_UI_RESULT_OK ||
      rows != input.item_count || columns != 3)
    return false;
  const std::array<std::string_view, 3> captions{rtl ? "الملف" : "File", rtl ? "المالك" : "Owner", "Status"};
  constexpr std::array<uint32_t, 3> projection{1, 2, 0};
  for (uint32_t column = 0; column < columns; ++column) {
    const char* value = nullptr;
    uint32_t size = 0;
    if (plainroot_ui_table_get_header_v1(widget, column, &value, &size) != PLAINROOT_UI_RESULT_OK ||
        std::string_view(value, size) != captions[column]) return false;
    for (uint32_t row = 0; row < rows; ++row) {
      const auto& expected = input.items[row].fields[projection[column]].value.text;
      if (plainroot_ui_table_get_cell_v1(widget, row, column, &value, &size) != PLAINROOT_UI_RESULT_OK ||
          std::string_view(value, size) != std::string_view(expected.data, expected.size)) return false;
    }
  }
  return true;
}

bool keyboard_page(plainroot_ui_context* context, const plainroot_ui_widget* root) {
  const auto* scroll = fixture::named(root, "Project files", PLAINROOT_UI_WIDGET_SCROLL_AREA);
  float x = 0, y = 0, after = 0;
  if (!scroll || plainroot_ui_scroll_area_get_offset_v1(scroll, &x, &y) != PLAINROOT_UI_RESULT_OK ||
      !fixture::activate(root, "Project files", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, PLAINROOT_UI_WIDGET_SCROLL_AREA))
    return false;
  for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    plainroot_ui_event_v1 event{};
    event.struct_size = sizeof(event);
    event.type = type;
    event.key = PLAINROOT_UI_KEY_PAGE_DOWN;
    event.modifiers = PLAINROOT_UI_MODIFIER_SHIFT;
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK) return false;
  }
  return plainroot_ui_scroll_area_get_offset_v1(scroll, &after, &y) == PLAINROOT_UI_RESULT_OK && x != after && y == 0;
}

template<class Apply>
bool exercise(plainroot_ui_context* context, const plainroot_ui_widget* root, bool rtl, Apply apply) {
  const std::array first{text("Clean"), text(long_title), text("Design")};
  const std::array second{text("Modified"), text("Meson"), text("Build")};
  const std::array edited{text("Saved"), text("Meson"), text("Build")};
  std::array rows{item(42, first.data()), item(72, second.data())};
  if (!check_contents(root, snapshot(nullptr, 0), rtl) ||
      !apply(snapshot(rows.data(), rows.size())) || !check_contents(root, snapshot(rows.data(), rows.size()), rtl))
    return false;
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v1(context, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto& [width, height] : {std::pair{390, 844}, {768, 1024}, {1366, 768}})
      if (!fixture::layout(context, width, height)) return false;
  }
  if (!fixture::layout(context, 390, 844) || !keyboard_page(context, root)) return false;

  rows = {item(72, edited.data()), item(42, first.data())};
  const auto reordered = snapshot(rows.data(), rows.size());
  if (!apply(reordered) || !check_contents(root, reordered, rtl)) return false;
  const std::array duplicates{rows[0], rows[0]};
  if (apply(snapshot(duplicates.data(), duplicates.size())) || !check_contents(root, reordered, rtl))
    return false;
  auto wrong_key_type = reordered;
  wrong_key_type.key_type = PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT;
  if (apply(wrong_key_type) || !check_contents(root, reordered, rtl)) return false;
  auto other_fields = fields;
  other_fields[1].name_utf8 = "other";
  auto missing_field = reordered;
  missing_field.fields = other_fields.data();
  if (apply(missing_field) || !check_contents(root, reordered, rtl)) return false;
  const auto removed = snapshot(rows.data(), 1);
  return apply(removed) && check_contents(root, removed, rtl) &&
      apply(snapshot(nullptr, 0)) && check_contents(root, snapshot(nullptr, 0), rtl);
}

fixture::Context context_for(bool rtl) {
  return {plainroot::designer::create_context(rtl ? "ar" : "en", rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

bool run_cpp(bool rtl) {
  auto context = context_for(rtl);
  plainroot_generated_view::Host host{};
  host.data = &rtl;
  host.translate = [](void* data, std::string_view value, std::string_view key) {
    return translate(value, key, *static_cast<const bool*>(data));
  };
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, rtl, [&](const auto& value) {
        return plainroot_generated_view::set_table_collection(host, "table_1", value) == PLAINROOT_TOOLKIT_RESULT_OK;
      });
}

#ifdef TEST_LUA_EXPORT
bool validate_bundle(const char* manifest_path, const char* view_path) {
  auto context = context_for(false);
  plainroot_toolkit_lua_application_manifest* manifest = nullptr;
  std::array<char, 512> error{};
  if (!context || plainroot_toolkit_lua_application_manifest_load_v1(
        manifest_path, nullptr, &manifest, error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const plainroot_toolkit_lua_manifest_view_source_v1 source{sizeof(source), "workspace", 9, view_path, nullptr};
  const bool passed = plainroot_toolkit_lua_application_manifest_validate_views_v1(
      manifest, context.get(), &source, 1, error.data(), error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  if (!passed) std::cerr << error.data() << '\n';
  plainroot_toolkit_lua_application_manifest_release_v1(manifest);
  return passed;
}

bool run_lua(const char* path, bool rtl) {
  auto context = context_for(rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  const auto initial = snapshot(nullptr, 0);
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.model_collections = &initial;
  options.model_collection_count = 1;
  options.user_data = &rtl;
  options.translate = [](void* data, const char* value, uint32_t count, const char* key, uint32_t key_count, uint32_t* out) {
    const auto translation = translate({value, count}, {key, key_count}, *static_cast<const bool*>(data));
    *out = translation.size();
    return translation.data();
  };
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path, &options, &view,
        error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const bool passed = exercise(context.get(), root, rtl, [&](const auto& value) {
    return plainroot_toolkit_lua_view_set_collection_v1(view, &value, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  });
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
#ifdef TEST_LUA_EXPORT
  if (argc < 2 || argc > 3 || (argc == 3 && !validate_bundle(argv[2], argv[1]))) return 1;
#endif
  for (const bool rtl : {false, true}) {
    if (!run_cpp(rtl)) {
      std::cerr << "C++ table collection test failed, RTL=" << rtl << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (!run_lua(argv[1], rtl)) {
      std::cerr << "Lua table collection test failed, RTL=" << rtl << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
