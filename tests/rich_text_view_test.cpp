#include "rich_text_view.hpp"
#include "ui_fixture.hpp"

#include <plainroot/render/render.h>
#include <plainroot/ui/theme.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>
#include <memory>
#include <vector>

namespace {

constexpr std::array<std::string_view, 3> commands{"guide.open", "reference.open", "support.open"};

struct HostState {
  const char* language;
  std::vector<std::string> activations;
  std::vector<std::string> span_contexts;
  std::string translated;
};

std::string_view translate(HostState& state, std::string_view text, std::string_view context) {
  if (!context.starts_with("Designer span ")) return text;
  state.span_contexts.emplace_back(context);
  if (context.ends_with(":topic")) {
    const auto language = std::string_view(state.language);
    if (language == "ar") return state.translated = "المرجع";
    if (language == "he") return state.translated = "המדריך";
    if (language == "ru") return state.translated = "справочник";
    if (language == "de") return state.translated = "die Referenz";
  }
  return text;
}

bool key(plainroot_ui_context* context, uint32_t code) {
  for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    const plainroot_ui_event_v1 event{sizeof(event), type, code, 0, 0, 0};
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK) return false;
  }
  return true;
}

bool exercise(plainroot_ui_context* context, plainroot_ui_widget* root, HostState& state) {
  if (!fixture::named(root, "Read the guide", PLAINROOT_UI_WIDGET_LINK) ||
      !fixture::named(root, "Reference links", PLAINROOT_UI_WIDGET_RICH_TEXT) ||
      state.span_contexts != std::vector<std::string>{
          "Designer span 2:intro", "Designer span 2:topic", "Designer span 2:separator",
          "Designer span 2:support", "Designer span 2:important", "Designer span 2:underlined",
          "Designer span 2:obsolete", "Designer span 2:command"})
    return false;

  std::unique_ptr<plainroot_render_command_list_v2, decltype(&plainroot_render_command_list_v2_destroy)>
      list(plainroot_render_command_list_v2_create(), plainroot_render_command_list_v2_destroy);
  if (!list) return false;
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v1(context, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto& [width, height] : {std::pair{390, 844}, {768, 1024}, {1366, 768}}) {
      plainroot_render_command_list_v2_clear(list.get());
      if (!fixture::layout(context, width, height) ||
          plainroot_ui_context_emit_v1(context, list.get()) != PLAINROOT_UI_RESULT_OK ||
          plainroot_render_command_list_v2_count(list.get()) < 3) return false;
    }
  }
  for (const auto action : commands) {
    if (!key(context, PLAINROOT_UI_KEY_TAB) || !key(context, PLAINROOT_UI_KEY_ENTER) ||
        state.activations.empty() || state.activations.back() != action)
      return false;
  }
  return state.activations.size() == commands.size();
}

fixture::Context context_for(const char* language, bool rtl) {
  return {plainroot::designer::create_context(language,
              rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR, true),
          plainroot_ui_context_destroy};
}

bool test_cpp(const char* language, bool rtl) {
  auto context = context_for(language, rtl);
  HostState state{language, {}, {}, {}};
  plainroot_generated_view::Host host{};
  host.data = &state;
  host.action = [](void* data, std::string_view action) {
    static_cast<HostState*>(data)->activations.emplace_back(action);
  };
  host.translate = [](void* data, std::string_view text, std::string_view context) {
    return translate(*static_cast<HostState*>(data), text, context);
  };
  auto* root = context ? plainroot_generated_view::create(context.get(), host) : nullptr;
  return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK &&
      exercise(context.get(), root, state);
}

#ifdef TEST_LUA_EXPORT
bool test_lua(const char* path, const char* language, bool rtl) {
  auto context = context_for(language, rtl);
  auto* root = context ? plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1) : nullptr;
  if (!root || plainroot_ui_context_set_root_v1(context.get(), root) != PLAINROOT_UI_RESULT_OK) return false;
  HostState state{language, {}, {}, {}};
  std::array<plainroot_toolkit_lua_action_definition_v1, commands.size()> definitions{};
  for (std::size_t index = 0; index < definitions.size(); ++index)
    definitions[index] = {sizeof(definitions[index]), commands[index].data(),
        static_cast<uint32_t>(commands[index].size()), nullptr, 0};

  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.user_data = &state;
  options.action_definitions = definitions.data();
  options.action_definition_count = definitions.size();
  options.action_event = [](void* data, const plainroot_toolkit_lua_action_event_v1* event) {
    if (event->argument_count == 0)
      static_cast<HostState*>(data)->activations.emplace_back(event->action_id_utf8, event->action_id_length);
  };
  options.translate = [](void* data, const char* text, uint32_t text_size,
                         const char* context, uint32_t context_size, uint32_t* translated_size) {
    const auto result = translate(*static_cast<HostState*>(data), {text, text_size}, {context, context_size});
    *translated_size = static_cast<uint32_t>(result.size());
    return result.data();
  };
  std::array<char, 512> error{};
  plainroot_toolkit_lua_view* rejected = nullptr;
  auto incomplete = options;
  --incomplete.action_definition_count;
  if (plainroot_toolkit_lua_view_create_v1(context.get(), root, path,
          &incomplete, &rejected, error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT ||
      rejected != nullptr || !std::string_view(error.data()).contains("support.open"))
    return false;
  state.span_contexts.clear();
  plainroot_toolkit_lua_view* view = nullptr;
  if (plainroot_toolkit_lua_view_create_v1(
          context.get(), root, path, &options, &view, error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const bool passed = exercise(context.get(), root, state);
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  for (const auto& [language, rtl] : {std::pair{"en", false}, {"de", false}, {"ru", false},
                                      {"ar", true}, {"he", true}}) {
    if (!test_cpp(language, rtl)) {
      std::cerr << "C++ link and rich text parity failed for " << language << '\n';
      return 1;
    }
#ifdef TEST_LUA_EXPORT
    if (argc != 2 || !test_lua(argv[1], language, rtl)) {
      std::cerr << "Lua link and rich text parity failed for " << language << '\n';
      return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
  }
}
