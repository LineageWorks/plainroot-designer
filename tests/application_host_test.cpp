#include "application_design.hpp"
#include "application_fixture.hpp"
#include "application_window_fixture.hpp"
#include "ui_fixture.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/toolkit/toolkit.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>

namespace {

using namespace plainroot::designer;
namespace generated = plainroot_generated_view;

constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};

std::string_view translate(std::string_view message, std::string_view context) {
  static thread_local std::string source;
  source = message;
  return plainroot_i18n_pgettext_v1("plainroot-designer-fixture",
      std::string(context).c_str(), source.c_str());
}

struct Fixture {
  fixture::Context context{nullptr, plainroot_ui_context_destroy};
  std::unique_ptr<plainroot_toolkit_navigation_host, decltype(&plainroot_toolkit_navigation_host_destroy)>
      navigation{nullptr, plainroot_toolkit_navigation_host_destroy};
  std::map<std::string, std::uint32_t> routes;
  std::string action;

  bool create(std::string_view app_title) {
    const auto* language = plainroot_i18n_language_tag_v1();
    const auto direction = plainroot_i18n_get_layout_direction_for_tag_v1(language) ==
        PLAINROOT_I18N_LAYOUT_DIRECTION_RTL ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR;
    context.reset(create_context(language, direction));
    if (!context) return false;
    const plainroot_toolkit_navigation_host_options_v1 options{sizeof(options),
        app_title.data(), static_cast<std::uint32_t>(app_title.size())};
    plainroot_toolkit_navigation_host* host = nullptr;
    if (plainroot_toolkit_navigation_host_create_v1(context.get(), &options, &host) !=
        PLAINROOT_TOOLKIT_RESULT_OK) return false;
    navigation.reset(host);
    return plainroot_ui_context_set_root_v1(context.get(), root()) == PLAINROOT_UI_RESULT_OK;
  }

  plainroot_ui_widget* root() const {
    return plainroot_toolkit_navigation_host_get_widget_v1(navigation.get());
  }

  bool add(std::string_view id, std::string_view title, plainroot_ui_widget* page) {
    const auto number = static_cast<std::uint32_t>(routes.size() + 1);
    return page && routes.emplace(id, number).second &&
        plainroot_toolkit_navigation_host_add_destination_v1(navigation.get(), number, title.data(),
            static_cast<std::uint32_t>(title.size()), page) == PLAINROOT_TOOLKIT_RESULT_OK;
  }

  bool navigate(std::string_view id) {
    const auto route = routes.find(std::string(id));
    return route != routes.end() && plainroot_toolkit_navigation_host_set_active_v1(
        navigation.get(), route->second) == PLAINROOT_TOOLKIT_RESULT_OK;
  }

  bool activate(std::string_view text, std::string_view context, std::uint32_t role = PLAINROOT_UI_WIDGET_BUTTON,
                std::uint32_t operation = PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) const {
    return fixture::activate(root(), translate(text, context), operation, role);
  }

  bool exercise(std::string_view initial, bool native_slot_attached) {
    if (!navigate(initial) || !fixture::layout(context.get(), sizes[0].first, sizes[0].second) ||
        !native_slot_attached || !fixture::named(root(), "Native document placeholder") ||
        !fixture::named(root(), translate("Main heading", "Designer widget 116173028")) ||
        !fixture::named(root(), translate("Document heading", "Designer widget 947874241"))) return false;
    const auto* original = fixture::named(root(), translate("Draft name", "Designer widget 1"),
                                         PLAINROOT_UI_WIDGET_TEXT_FIELD);
    if (!original || !activate("Draft name", "Designer widget 1", PLAINROOT_UI_WIDGET_TEXT_FIELD,
                               PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ||
        plainroot_ui_context_insert_text_v1(context.get(), "123", 3) != PLAINROOT_UI_RESULT_OK)
      return false;
    for (const auto& [width, height] : sizes) {
      if (!fixture::layout(context.get(), width, height)) return false;
    }
    plainroot_ui_accessibility_info_v1 access{};
    access.struct_size = sizeof(access);
    if (plainroot_ui_widget_accessibility_v1(original, &access) != PLAINROOT_UI_RESULT_OK ||
        !(access.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) ||
        !activate("Configure", "Designer widget 2") || action != "route.settings" ||
        !navigate("settings") || !fixture::layout(context.get(), 1366, 768) ||
        !activate("Return to workspace", "Designer widget 12") || action != "route.workspace" ||
        !navigate("workspace") || !fixture::layout(context.get(), 1366, 768) ||
        !activate("Open details", "Designer widget 3") || action != "dialog.details" ||
        !activate("About this application", "Designer widget 5") || action != "application.about" ||
        !activate("Choose a file", "Designer widget 6") || action != "application.choose")
      return false;
    const char* text = nullptr;
    std::uint32_t length = 0;
    return fixture::named(root(), translate("Draft name", "Designer widget 1"),
                          PLAINROOT_UI_WIDGET_TEXT_FIELD) == original &&
        plainroot_ui_text_field_get_text_v1(original, &text, &length) == PLAINROOT_UI_RESULT_OK &&
        text && std::string_view(text, length).contains("123");
  }
};

bool attach_slot(Fixture& fixture, plainroot_ui_widget* slot) {
  if (!slot) return false;
  constexpr std::string_view name = "Native document placeholder";
  auto* label = plainroot_ui_label_create_v1(fixture.context.get(), name.data(), name.size(),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0);
  return label && plainroot_ui_widget_add_child_v1(slot, label) == PLAINROOT_UI_RESULT_OK;
}

bool test_cpp() {
  Fixture fixture;
  if (!fixture.create(translate(generated::application_name, "Application name"))) return false;
  struct Data { Fixture* fixture; bool slot = false; } data{&fixture};
  std::array<generated::Host, generated::views.size()> hosts{};
  bool details = false;
  plainroot_ui_widget* dialog = nullptr;
  for (std::size_t index = 0; index < generated::views.size(); ++index) {
    const auto& entry = generated::views[index];
    auto& host = hosts[index];
    host.data = &data;
    host.translate = [](void*, std::string_view message, std::string_view context) {
      return translate(message, context);
    };
    host.action = [](void* user_data, std::string_view command) {
      static_cast<Data*>(user_data)->fixture->action = command;
    };
    host.slot = [](void* user_data, std::string_view id, plainroot_ui_widget* slot) {
      auto& data = *static_cast<Data*>(user_data);
      if (id == "document_region") data.slot = attach_slot(*data.fixture, slot);
    };
    auto* page = entry.create(fixture.context.get(), host);
    if (entry.dialog) {
      details = page && fixture::named(page, translate("Session name", "Designer widget 21")) &&
                !generated::validate(host);
      dialog = page;
    } else if (!fixture.add(entry.id, translate(entry.title, entry.context), page)) {
      return false;
    }
  }
  for (const auto& shortcut : generated::shortcuts) {
    std::uint32_t key = 0, modifiers = 0;
    if (plainroot_toolkit_shortcut_parse_v1(shortcut.chord.data(), &key, &modifiers) !=
        PLAINROOT_TOOLKIT_RESULT_OK) return false;
  }
  const bool exercised = details && generated::shortcuts.size() == 3 &&
      fixture.exercise(generated::initial_route, data.slot) &&
      run_application_window_fixture(fixture.context.get(), fixture.navigation.get(), dialog);
  fixture.navigation.reset();
  fixture.context.reset();
  return exercised;
}

#ifdef TEST_LUA_EXPORT
const char* lua_translate(void*, const char* message, std::uint32_t message_length,
                          const char* context, std::uint32_t context_length, std::uint32_t* length) {
  // The adapter copies the result after this callback returns.
  static thread_local std::string translated;
  translated = translate({message, message_length}, context ? std::string_view(context, context_length)
                                                            : std::string_view{});
  *length = static_cast<std::uint32_t>(translated.size());
  return translated.c_str();
}

bool test_lua(const std::filesystem::path& manifest_path) {
  std::array<char, 512> error{};
  plainroot_toolkit_lua_application_manifest_options_v1 manifest_options{};
  manifest_options.struct_size = sizeof(manifest_options);
  manifest_options.translate = lua_translate;
  plainroot_toolkit_lua_application_manifest* loaded = nullptr;
  if (plainroot_toolkit_lua_application_manifest_load_v1(manifest_path.c_str(), &manifest_options,
      &loaded, error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  const std::unique_ptr<plainroot_toolkit_lua_application_manifest,
      decltype(&plainroot_toolkit_lua_application_manifest_release_v1)> manifest(
          loaded, plainroot_toolkit_lua_application_manifest_release_v1);
  plainroot_toolkit_lua_manifest_identity_v1 identity{};
  identity.struct_size = sizeof(identity);
  plainroot_toolkit_lua_manifest_window_v1 window{};
  window.struct_size = sizeof(window);
  if (plainroot_toolkit_lua_application_manifest_get_identity_v1(loaded, &identity) !=
          PLAINROOT_TOOLKIT_LUA_RESULT_OK ||
      plainroot_toolkit_lua_application_manifest_get_window_v1(loaded, 0, &window) !=
          PLAINROOT_TOOLKIT_LUA_RESULT_OK ||
      plainroot_toolkit_lua_application_manifest_route_count_v1(loaded) != 2) return false;
  Fixture fixture;
  if (!fixture.create({identity.name_utf8, identity.name_length})) return false;

  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.translate = lua_translate;
  options.user_data = &fixture;
  options.action = [](void* data, const char* id, std::uint32_t size) {
    static_cast<Fixture*>(data)->action.assign(id, size);
  };
  struct LoadedView {
    void operator()(plainroot_toolkit_lua_view* view) const {
      (void)plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0);
    }
  };
  std::vector<std::unique_ptr<plainroot_toolkit_lua_view, LoadedView>> views;
  std::map<std::string, std::pair<std::filesystem::path, plainroot_toolkit_lua_manifest_resource_v1>> resources;
  for (std::uint32_t index = 0; index < plainroot_toolkit_lua_application_manifest_resource_count_v1(loaded);
       ++index) {
    plainroot_toolkit_lua_manifest_resource_v1 resource{};
    resource.struct_size = sizeof(resource);
    if (plainroot_toolkit_lua_application_manifest_get_resource_v1(loaded, index, &resource) !=
        PLAINROOT_TOOLKIT_LUA_RESULT_OK) return false;
    const std::filesystem::path name(std::string(resource.path_utf8, resource.path_length));
    if (name.filename() != name) return false;
    resources.emplace(std::string(resource.id_utf8, resource.id_length),
                      std::pair{manifest_path.parent_path() / name, resource});
  }
  std::vector<plainroot_toolkit_lua_manifest_view_source_v1> sources;
  for (const auto& entry : resources) {
    const auto& [path, resource] = entry.second;
    sources.push_back({sizeof(sources[0]), resource.id_utf8, resource.id_length, path.c_str(), &options});
  }
  if (plainroot_toolkit_lua_application_manifest_validate_views_v1(loaded, fixture.context.get(),
      sources.data(), sources.size(), error.data(), error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }
  bool attached = false;
  bool details = false;
  plainroot_ui_widget* dialog = nullptr;
  for (const auto& entry : generated::views) {
    const auto resource = resources.find(std::string(entry.id));
    if (resource == resources.end()) return false;
    auto* page = plainroot_ui_box_create_v1(fixture.context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
    plainroot_toolkit_lua_view* view = nullptr;
    if (!page || plainroot_toolkit_lua_view_create_v1(fixture.context.get(), page,
        resource->second.first.c_str(), &options, &view, error.data(), error.size()) !=
        PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      std::cerr << error.data() << '\n';
      return false;
    }
    views.emplace_back(view);
    if (entry.id == "workspace")
      attached = attach_slot(fixture, plainroot_toolkit_lua_view_get_slot_v1(view, "document_region", 15));
    if (entry.dialog) {
      dialog = page;
      std::uint32_t accepted = 1;
      details = fixture::named(page, translate("Session name", "Designer widget 21")) &&
          plainroot_toolkit_lua_view_validate_v1(view, &accepted, error.data(), error.size()) ==
              PLAINROOT_TOOLKIT_LUA_RESULT_OK && !accepted;
    } else if (!fixture.add(entry.id, translate(entry.title, entry.context), page)) {
      return false;
    }
  }
  return details && fixture.exercise({window.initial_route_utf8, window.initial_route_length}, attached) &&
      run_application_window_fixture(fixture.context.get(), fixture.navigation.get(), dialog);
}
#endif

bool test_view_rename(const ApplicationDesign& original) {
  auto project = original;
  auto& settings = project.views[1].document;
  settings.nodes.push_back({13, Kind::navigation_drawer, "Destinations", {}, {}, false});
  settings.nodes.back().selection = {{{1, "Workspace", "home", "workspace"}, {2, "Settings", "settings", "settings"}}, 1};
  settings.nodes.push_back({14, Kind::split_button, "Jump to view", {}, "dialog.details", false});
  settings.nodes.back().secondary_action = "route.workspace";
  settings.nodes.push_back({15, Kind::rich_text, "Help", {}, {}, false});
  settings.nodes.back().spans = {{"open", "Open Workspace", {}, "route.workspace"}};
  settings.nodes.push_back({16, Kind::button, "Custom command", {}, "host.route.workspace", false});
  settings.next_id = 17;
  project.shortcuts.push_back({"window", "route.workspace", "Ctrl+W"});
  project.shortcuts.push_back({"window", "route.alias", "Ctrl+L"});
  const auto baseline = encode_application(project);
  const auto expanded = expand_view(project, project.views.front());
  if (!baseline || !expanded || rename_application_view(project, "workspace", "settings") ||
      rename_application_view(project, "workspace", "alias") || rename_application_view(project, "missing", "new_page") ||
      rename_application_view(project, "workspace", "bad ID") || encode_application(project) != baseline) return false;

  if (!rename_application_view(project, "workspace", "start") ||
      !rename_application_view(project, "details", "about_details") ||
      !rename_application_view(project, "heading", "section_header")) return false;
  const auto& nodes = project.views[1].document.nodes;
  const auto updated = expand_view(project, project.views.front());
  if (!updated || project.initial_route != "start" || project.views.front().id != "start" ||
      nodes[1].action != "route.start" || nodes[2].selection.options[0].route != "start" ||
      nodes[2].selection.options[1].route != "settings" || nodes[3].action != "dialog.about_details" ||
      nodes[3].secondary_action != "route.start" || nodes[4].spans[0].action != "route.start" ||
      nodes[5].action != "host.route.workspace" || project.shortcuts[1].command != "dialog.about_details" ||
      project.shortcuts[2].command != "dialog.close" || project.shortcuts[3].command != "route.start") return false;
  for (std::size_t index = 0; index < original.views.front().instances.size(); ++index) {
    const auto& before = original.views.front().instances[index];
    const auto& after = project.views.front().instances[index];
    if (after.partial != "section_header" || after.id != before.id || after.overrides != before.overrides) return false;
  }
  const auto before_label = std::ranges::find(expanded->nodes, "Document heading", &Node::label);
  const auto after_label = std::ranges::find(updated->nodes, "Document heading", &Node::label);
  if (before_label == expanded->nodes.end() || after_label == updated->nodes.end() || before_label->id != after_label->id)
    return false;
  const auto contents = encode_application(project);
  const auto reopened = contents ? decode_application(*contents) : std::nullopt;
  const auto bundle = reopened ? generate_application(*reopened) : std::nullopt;
  return bundle && bundle->contains("view_start.ui.lua") && !bundle->contains("view_workspace.ui.lua") &&
      bundle->contains("view_about_details.ui.lua") && bundle->at("application.hpp").contains("create_start") &&
      bundle->at("application.hpp").contains("route.start") && bundle->at("application.lua").contains("initial_route = \"start\"") &&
      bundle->at("view_settings.ui.lua").contains("route.start") && bundle->at("host.lua").contains("dialog.about_details");
}

bool test_model(const char* path) {
  std::ifstream input(path);
  const std::string bytes((std::istreambuf_iterator<char>(input)), {});
  const auto project = decode_application(bytes);
  if (!project) return false;
  const auto roundtrip = encode_application(*project);
  const auto reopened = roundtrip ? decode_application(*roundtrip) : std::nullopt;
  const auto bundle = generate_application(*project);
  if (!reopened || !bundle || bundle != generate_application(*reopened) || !test_view_rename(*project)) return false;
  const auto main = expand_view(*project, project->views.front());
  if (!main || std::ranges::find(main->nodes, "Main heading", &Node::label) == main->nodes.end() ||
      std::ranges::find(main->nodes, "Document heading", &Node::label) == main->nodes.end()) return false;

  auto with_content = *project;
  auto& workspace = with_content.views.front().document;
  const auto paragraph_id = workspace.next_id++;
  const auto note_id = workspace.next_id++;
  const auto dropdown_id = workspace.next_id++;
  workspace.nodes.push_back({paragraph_id, Kind::paragraph, "Outline heading", "Read this\nfirst.", {}, false});
  workspace.nodes.push_back({note_id, Kind::text_area, "Notes", "Saved draft", {}, false});
  workspace.nodes.back().placeholder = "Add notes";
  workspace.nodes.push_back({dropdown_id, Kind::dropdown, "Source", {}, {}, false});
  workspace.nodes.back().selection = {{{-7, "Remote"}, {11, "Local"}}, -7};
  const auto content_bytes = encode_application(with_content);
  const auto content_reopened = content_bytes ? decode_application(*content_bytes) : std::nullopt;
  if (!content_reopened || encode_application(*content_reopened) != content_bytes) return false;
  const auto content = generate_application(with_content);
  if (!content) return false;
  const auto& template_bytes = content->at("messages.pot");
  if (!template_bytes.contains("msgctxt \"Designer paragraph " + std::to_string(paragraph_id) +
          "\"\nmsgid \"Read this\\nfirst.\"") ||
      !template_bytes.contains("msgctxt \"Designer placeholder " + std::to_string(note_id) +
          "\"\nmsgid \"Add notes\"") ||
      !template_bytes.contains("msgctxt \"Designer option " + std::to_string(dropdown_id) +
          ":-7\"\nmsgid \"Remote\"") ||
      template_bytes.contains("Saved draft") || template_bytes.contains("Outline heading")) return false;

  auto invalid = *project;
  invalid.initial_route = "missing";
  if (encode_application(invalid)) return false;
  invalid = *project;
  invalid.views.back().instances.push_back({76, "heading", 0, 0, {}});
  if (encode_application(invalid)) return false;
  invalid = *project;
  invalid.shortcuts.push_back({"window", "route.settings", "Ctrl+D"});
  if (encode_application(invalid)) return false;
  invalid = *project;
  invalid.views.front().document.nodes[1].action = "route.missing";
  if (encode_application(invalid)) return false;
  invalid.views.front().document.nodes[1].kind = Kind::link;
  if (encode_application(invalid)) return false;
  invalid.views.front().document.nodes[1].action = "dialog.settings";
  if (encode_application(invalid)) return false;
  invalid.views.front().document.nodes[1].action = "route.settings";
  if (!encode_application(invalid)) return false;
  invalid.views.front().document.nodes[1] = {2, Kind::rich_text, "Help", {}, {}, false};
  invalid.views.front().document.nodes[1].spans.push_back({"help", "Help", {}, "route.missing"});
  return !encode_application(invalid);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return 1;
  std::array<char, 512> error{};
  plainroot_i18n_options_v1 options{};
  options.struct_size = sizeof(options);
  if (plainroot_i18n_initialize_v1(&options, error.data(), error.size()) != PLAINROOT_I18N_RESULT_OK ||
      plainroot_i18n_bind_domain_v1("plainroot-designer-fixture", nullptr,
          error.data(), error.size()) != PLAINROOT_I18N_RESULT_OK) return 1;
  if (const char* expected = std::getenv("PLAINROOT_DESIGNER_FIXTURE_LANGUAGE")) {
    const std::string_view language = plainroot_i18n_language_tag_v1();
    if (language.substr(0, 2) != expected) {
      std::cerr << "System locale unavailable for " << expected << '\n';
      return 77;
    }
    if (language.substr(0, 2) != "en" && translate("Layout Lab", "Application name") == "Layout Lab") {
      std::cerr << "The generated application catalog was not loaded for " << expected << '\n';
      return 1;
    }
  }
  if (!test_model(argv[1])) {
    std::cerr << "Application validation, expansion, or reproducibility failed\n";
    return 1;
  }
  if (!test_cpp()) {
    std::cerr << "The native application fixture failed\n";
    return 1;
  }
#ifdef TEST_LUA_EXPORT
  if (argc != 3 || !test_lua(argv[2])) {
    std::cerr << "The Lua application fixture failed\n";
    return 1;
  }
#endif
}
