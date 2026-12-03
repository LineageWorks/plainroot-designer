#include "application_design.hpp"
#include "application_fixture.hpp"
#include "application_window_fixture.hpp"
#include "ui_fixture.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/toolkit/toolkit.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/config/config.hpp>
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
#include <span>

namespace {

using namespace plainroot::designer;
namespace generated = plainroot_generated_view;

constexpr std::array sizes{std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}};
struct Page {
  std::string id, title;
  plainroot_ui_widget* widget;
};

struct RouteTarget {
  std::uint32_t destination;
  plainroot_ui_widget* tabs = nullptr;
  std::uint32_t tab = 0;
};

std::string_view translate(std::string_view message, std::string_view context) {
  if (message.empty()) return {};
  static thread_local std::string source;
  source = message;
  return plainroot_i18n_pgettext_v1("plainroot-designer-fixture",
      std::string(context).c_str(), source.c_str());
}

bool check_about(const FixtureAbout& about) {
  return about.name == translate("Layout Lab", "Application name") && about.version == "1.0.0" &&
      about.summary == translate("A generated application fixture.", "Application summary") &&
      about.title == translate("About Layout Lab", "Application about") &&
      about.version_label == translate("Version", "Application about") &&
      about.credits_heading == translate("Credits", "Application about") &&
      about.close_label == translate("Close", "Application about") && about.logo_resource == "layout_lab_logo" &&
      about.credits.size() == 2 && about.credits[0].first == translate("Design", "Application credit role") &&
      about.credits[0].second == "Layout Lab team" && about.credits[1].first == translate("Testing", "Application credit role") &&
      about.credits[1].second == "Layout Lab quality and accessibility team";
}

bool check_shortcuts(const std::vector<FixtureShortcut>& shortcuts) {
  if (shortcuts.size() != 3 || shortcuts[0].scope != "application" || shortcuts[0].command != "application.about" ||
      shortcuts[1].scope != "window" || shortcuts[1].command != "dialog.details" ||
      shortcuts[2].scope != "modal" || shortcuts[2].command != "dialog.close" ||
      shortcuts[1].chord != shortcuts[2].chord) return false;
  for (const auto& shortcut : shortcuts) {
    std::uint32_t key = 0, modifiers = 0;
    if (plainroot_toolkit_shortcut_parse_v1(shortcut.chord.c_str(), &key, &modifiers) !=
        PLAINROOT_TOOLKIT_RESULT_OK) return false;
  }
  return true;
}

bool check_dialogs(const std::vector<FixtureDialog>& dialogs) {
  if (dialogs.size() != 2) return false;
  const auto& details = dialogs[0];
  const auto& confirmation = dialogs[1];
  return details.id == "details" && details.presentation == "bottom_sheet" && details.content &&
      confirmation.id == "keep_changes" && confirmation.presentation == "confirmation" &&
      confirmation.title == translate("Review draft", "Designer view keep_changes") &&
      confirmation.message == translate("Keep the current changes?", "Designer dialog keep_changes message") &&
      confirmation.confirm_label == translate("Keep changes", "Designer dialog keep_changes confirm") &&
      confirmation.cancel_label == translate("Continue editing", "Designer dialog keep_changes cancel") &&
      confirmation.confirm_action == "document.keep" && confirmation.cancel_action == "document.continue";
}

struct Fixture {
  fixture::Context context{nullptr, plainroot_ui_context_destroy};
  std::unique_ptr<plainroot_toolkit_navigation_host, decltype(&plainroot_toolkit_navigation_host_destroy)>
      navigation{nullptr, plainroot_toolkit_navigation_host_destroy};
  std::map<std::string, RouteTarget> routes;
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

  bool add(std::string_view title, std::uint32_t icon, std::span<const Page> pages) {
    if (pages.empty() || !pages.front().widget) return false;
    const auto number = static_cast<std::uint32_t>(routes.size() + 1);
    auto* content = pages.front().widget;
    if (pages.size() == 1) {
      if (!routes.emplace(pages.front().id, RouteTarget{number}).second) return false;
    } else {
      content = plainroot_ui_tabs_create_v1(context.get(), 1);
      if (!content) return false;
      for (std::size_t index = 0; index < pages.size(); ++index) {
        const auto& page = pages[index];
        auto* tab = plainroot_ui_tab_create_v1(context.get(), page.title.data(), page.title.size());
        if (!tab || !page.widget || plainroot_ui_widget_add_child_v1(tab, page.widget) != PLAINROOT_UI_RESULT_OK ||
            plainroot_ui_widget_add_child_v1(content, tab) != PLAINROOT_UI_RESULT_OK ||
            !routes.emplace(page.id, RouteTarget{number, content, static_cast<std::uint32_t>(index)}).second) return false;
      }
    }
    return plainroot_toolkit_navigation_host_add_destination_v2(navigation.get(), number, title.data(),
        title.size(), icon, content) == PLAINROOT_TOOLKIT_RESULT_OK;
  }

  bool navigate(std::string_view id) {
    const auto route = routes.find(std::string(id));
    if (route == routes.end()) return false;
    const auto& target = route->second;
    return (!target.tabs || plainroot_ui_tabs_set_active_v1(target.tabs, target.tab) == PLAINROOT_UI_RESULT_OK) &&
        plainroot_toolkit_navigation_host_set_active_v1(navigation.get(), target.destination) == PLAINROOT_TOOLKIT_RESULT_OK;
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
    const auto& workspace = routes.at("workspace");
    const auto& settings = routes.at("settings");
    if (!workspace.tabs || settings.tabs != workspace.tabs || workspace.destination != settings.destination ||
        workspace.tab != 0 || settings.tab != 1 ||
        !fixture::named(workspace.tabs, translate("Settings", "Designer view settings"), PLAINROOT_UI_WIDGET_TAB))
      return false;
    plainroot_ui_accessibility_info_v1 access{};
    access.struct_size = sizeof(access);
    if (plainroot_ui_widget_accessibility_v1(original, &access) != PLAINROOT_UI_RESULT_OK ||
        !(access.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) ||
        !activate("Configure", "Designer widget 2") || action != "route.settings" ||
        !navigate("settings") || !fixture::layout(context.get(), 1366, 768) ||
        !activate("Return to workspace", "Designer widget 12") || action != "route.workspace" ||
        !navigate("workspace") || !fixture::layout(context.get(), 1366, 768) ||
        !activate("Open details", "Designer widget 3") || action != "dialog.details" ||
        !activate("Review changes", "Designer widget 7") || action != "dialog.keep_changes" ||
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
  std::map<std::string_view, Page> pages;
  bool details = false;
  std::vector<FixtureDialog> dialogs;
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
      const auto& presentation = entry.presentation;
      const auto context = "Designer dialog " + std::string(entry.id);
      dialogs.push_back({std::string(entry.id), std::string(translate(entry.title, entry.context)),
          std::string(presentation.kind), std::string(translate(presentation.message, context + " message")),
          std::string(translate(presentation.confirm_label, context + " confirm")), std::string(presentation.confirm_action),
          std::string(translate(presentation.cancel_label, context + " cancel")), std::string(presentation.cancel_action), page});
      if (entry.id == "details")
        details = page && fixture::named(page, translate("Session name", "Designer widget 21")) && !generated::validate(host);
    } else pages.emplace(entry.id, Page{std::string(entry.id), std::string(translate(entry.title, entry.context)), page});
  }
  for (const auto& entry : generated::views) {
    if (entry.dialog || !entry.tab_group.empty()) continue;
    std::vector<Page> tabs{pages.at(entry.id)};
    for (const auto& tab : generated::views)
      if (tab.tab_group == entry.id) tabs.push_back(pages.at(tab.id));
    if (entry.id == "workspace" && entry.destination_icon != PLAINROOT_UI_ICON_HOME) return false;
    if (!fixture.add(tabs.front().title, entry.destination_icon, tabs)) return false;
  }
  const auto label = [](std::string_view message) { return std::string(translate(message, generated::about_context)); };
  FixtureAbout about{
      std::string(translate(generated::application_name, "Application name")), std::string(generated::application_version),
      std::string(translate(generated::application_summary, "Application summary")), label(generated::about_labels.title),
      label(generated::about_labels.version_label), label(generated::about_labels.credits_heading),
      label(generated::about_labels.close_label), std::string(generated::about_logo_resource), {}};
  for (const auto& credit : generated::about_credits)
    about.credits.emplace_back(translate(credit.role, generated::about_credit_context), credit.name);
  FixtureApplication application{std::string(generated::application_id), std::move(about), {}, std::move(dialogs)};
  for (const auto& shortcut : generated::shortcuts)
    application.shortcuts.push_back({std::string(shortcut.scope), std::string(shortcut.command), std::string(shortcut.chord)});
  const bool exercised = details && check_shortcuts(application.shortcuts) && check_about(application.about) &&
      check_dialogs(application.dialogs) &&
      fixture.exercise(generated::initial_route, data.slot) &&
      run_application_window_fixture(fixture.context.get(), fixture.navigation.get(), application);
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
  plainroot::config::Document host;
  std::string host_error;
  if (!plainroot::config::Document::load_lua((manifest_path.parent_path() / "host.lua").string(), &host, &host_error)) {
    std::cerr << host_error << '\n';
    return false;
  }
  const auto metadata = host.root().get("about");
  const auto text = [](plainroot::config::ValueView value) {
    return std::string(translate(value.get("message").string(), value.get("context").string()));
  };
  FixtureAbout about{
      {identity.name_utf8, identity.name_length}, {identity.version_utf8, identity.version_length},
      text(host.root().get("summary")), text(metadata.get("title")), text(metadata.get("version_label")),
      text(metadata.get("credits_heading")), text(metadata.get("close_label")),
      std::string(metadata.get("logo_resource").string()), {}};
  const auto credits = metadata.get("credits");
  for (std::size_t index = 0; index < credits.size(); ++index) {
    const auto credit = credits.at(index);
    about.credits.emplace_back(text(credit.get("role")), credit.get("name").string());
  }
  FixtureApplication application{{identity.id_utf8, identity.id_length}, std::move(about), {}, {}};
  const auto shortcuts = host.root().get("shortcuts");
  const auto string = [](plainroot::config::ValueView value) { return std::string(value.string()); };
  for (std::size_t index = 0; index < shortcuts.size(); ++index) {
    const auto shortcut = shortcuts.at(index);
    application.shortcuts.push_back({string(shortcut.get("scope")), string(shortcut.get("command")),
        string(shortcut.get("chord"))});
  }
  if (!check_about(application.about) || !check_shortcuts(application.shortcuts)) return false;
  Fixture fixture;
  if (!fixture.create({identity.name_utf8, identity.name_length})) return false;

  std::vector<plainroot_toolkit_lua_route_definition_v1> routes;
  for (std::uint32_t index = 0; index < plainroot_toolkit_lua_application_manifest_route_count_v1(loaded); ++index) {
    plainroot_toolkit_lua_manifest_route_v1 route{};
    route.struct_size = sizeof(route);
    if (plainroot_toolkit_lua_application_manifest_get_route_v1(loaded, index, &route) !=
        PLAINROOT_TOOLKIT_LUA_RESULT_OK) return false;
    routes.push_back({sizeof(routes.front()), route.id_utf8, route.id_length});
  }
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.translate = lua_translate;
  options.route_definitions = routes.data();
  options.route_definition_count = routes.size();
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
  plainroot_toolkit_lua_view* start = nullptr;
  std::map<std::string, plainroot_ui_widget*> pages;
  const std::string_view initial{window.initial_route_utf8, window.initial_route_length};
  const auto host_views = host.root().get("views");
  if (host_views.size() != resources.size()) return false;
  for (std::size_t index = 0; index < host_views.size(); ++index) {
    const auto entry = host_views.at(index);
    const auto id = string(entry.get("id"));
    bool is_dialog = false;
    const auto resource = resources.find(id);
    if (resource == resources.end() || !entry.get("dialog").boolean(&is_dialog)) return false;
    auto* page = plainroot_ui_box_create_v1(fixture.context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
    plainroot_toolkit_lua_view* view = nullptr;
    if (!page || plainroot_toolkit_lua_view_create_v1(fixture.context.get(), page,
        resource->second.first.c_str(), &options, &view, error.data(), error.size()) !=
        PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      std::cerr << error.data() << '\n';
      return false;
    }
    views.emplace_back(view);
    if (id == initial) start = view;
    if (id == "workspace")
      attached = attach_slot(fixture, plainroot_toolkit_lua_view_get_slot_v1(view, "document_region", 15));
    if (is_dialog) {
      application.dialogs.push_back({id, text(entry.get("title")), string(entry.get("presentation")),
          text(entry.get("message")), text(entry.get("confirm_label")), string(entry.get("confirm_action")),
          text(entry.get("cancel_label")), string(entry.get("cancel_action")), page});
      if (id == "details") {
        std::uint32_t accepted = 1;
        details = fixture::named(page, translate("Session name", "Designer widget 21")) &&
            plainroot_toolkit_lua_view_validate_v1(view, &accepted, error.data(), error.size()) ==
                PLAINROOT_TOOLKIT_LUA_RESULT_OK && !accepted;
      }
    } else pages.emplace(id, page);
  }

  plainroot_toolkit_lua_navigation_manifest_v1 navigation{};
  navigation.struct_size = sizeof(navigation);
  if (!start || plainroot_toolkit_lua_view_get_navigation_v1(start, &navigation) != PLAINROOT_TOOLKIT_LUA_RESULT_OK ||
      navigation.destination_count != 1 ||
      std::string_view(navigation.start_destination_utf8, navigation.start_destination_length) != "workspace" ||
      std::string_view(navigation.open_navigation_utf8, navigation.open_navigation_length) !=
          translate("Open navigation", "Designer navigation") ||
      std::string_view(navigation.close_navigation_utf8, navigation.close_navigation_length) !=
          translate("Close navigation", "Designer navigation")) return false;
  plainroot_toolkit_lua_navigation_destination_v1 destination{};
  destination.struct_size = sizeof(destination);
  if (plainroot_toolkit_lua_view_get_navigation_destination_v1(start, 0, &destination) != PLAINROOT_TOOLKIT_LUA_RESULT_OK ||
      destination.icon != PLAINROOT_UI_ICON_HOME || destination.tab_count != 2) return false;
  std::vector<Page> tabs;
  for (std::uint32_t index = 0; index < destination.tab_count; ++index) {
    plainroot_toolkit_lua_navigation_tab_v1 tab{};
    tab.struct_size = sizeof(tab);
    if (plainroot_toolkit_lua_view_get_navigation_tab_v1(start, 0, index, &tab) != PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return false;
    const std::string id(tab.page_id_utf8, tab.page_id_length);
    const auto page = pages.find(id);
    if (page == pages.end()) return false;
    tabs.push_back({id, {tab.label_utf8, tab.label_length}, page->second});
  }
  return fixture.add({destination.label_utf8, destination.label_length}, destination.icon, tabs) &&
      details && check_dialogs(application.dialogs) && fixture.exercise(initial, attached) &&
      run_application_window_fixture(fixture.context.get(), fixture.navigation.get(), application);
}
#endif

bool test_view_rename(const ApplicationDesign& original) {
  auto project = original;
  auto& confirmation = project.views.back().dialog;
  confirmation.confirm_action = "route.workspace";
  confirmation.cancel_action = "dialog.details";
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
      project.views.back().dialog.confirm_action != "route.start" ||
      project.views.back().dialog.cancel_action != "dialog.about_details" ||
      project.views[1].tab_group != "start" || project.views.front().destination_icon != "home" ||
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

bool test_navigation(const ApplicationDesign& project) {
  auto legacy = project;
  for (auto& view : legacy.views) view.dialog = {};
  const auto about_v3 = encode_application(legacy);
  const auto restored = about_v3 ? decode_application(*about_v3) : std::nullopt;
  if (!about_v3 || !about_v3->contains("\"application_version\": 3") || !restored ||
      restored->views[2].dialog.presentation != DialogPresentation::host || restored->about.title != legacy.about.title)
    return false;
  legacy.about = {};
  const auto grouped_v2 = encode_application(legacy);
  if (!grouped_v2 || !grouped_v2->contains("\"application_version\": 2") || !decode_application(*grouped_v2))
    return false;
  for (auto& view : legacy.views) {
    view.destination_icon.clear();
    view.tab_group.clear();
  }
  const auto legacy_bytes = encode_application(legacy);
  if (!legacy_bytes || !legacy_bytes->contains("\"application_version\": 1") || legacy_bytes->contains("\"navigation\"") ||
      !decode_application(*legacy_bytes)) return false;

  auto from_tab = project;
  from_tab.initial_route = "settings";
  const auto bundle = generate_application(from_tab);
  if (!bundle || !bundle->at("application.lua").contains("initial_route = \"settings\"") ||
      !bundle->at("view_settings.ui.lua").contains("start_destination = \"workspace\"") ||
      bundle->at("view_workspace.ui.lua").contains("start_destination") ||
      !bundle->at("host.lua").contains("tab_group = \"workspace\"")) return false;

  from_tab.views[1].tab_group.clear();
  const auto standalone = generate_application(from_tab);
  if (!standalone || !standalone->at("view_settings.ui.lua").contains("start_destination = \"settings\"") ||
      !standalone->at("view_settings.ui.lua").contains("page = \"settings\"") ||
      standalone->at("view_settings.ui.lua").contains("tabs =")) return false;

  auto invalid = project;
  invalid.views[0].tab_group = "settings";
  if (encode_application(invalid)) return false;
  invalid = project;
  invalid.views[1].tab_group = "missing";
  if (encode_application(invalid)) return false;
  invalid = project;
  invalid.views[1].tab_group = "details";
  if (encode_application(invalid)) return false;
  invalid = project;
  invalid.views[0].destination_icon = "missing_icon";
  if (encode_application(invalid)) return false;
  invalid = project;
  invalid.views[2].destination_icon = "home";
  return !encode_application(invalid);
}

bool test_model(const char* path) {
  std::ifstream input(path);
  const std::string bytes((std::istreambuf_iterator<char>(input)), {});
  const auto project = decode_application(bytes);
  if (!project) return false;
  const auto roundtrip = encode_application(*project);
  const auto reopened = roundtrip ? decode_application(*roundtrip) : std::nullopt;
  const auto bundle = generate_application(*project);
  if (!reopened || !bundle || bundle != generate_application(*reopened) || !test_navigation(*project) ||
      !test_view_rename(*project)) return false;
  auto invalid_about = *project;
  invalid_about.about.logo_resource = "../logo.png";
  if (encode_application(invalid_about)) return false;
  invalid_about = *project;
  invalid_about.about.credits.front().role.clear();
  if (encode_application(invalid_about)) return false;
  auto invalid_dialog = *project;
  invalid_dialog.views.back().dialog.confirm_action = "route.missing";
  if (encode_application(invalid_dialog)) return false;
  invalid_dialog = *project;
  invalid_dialog.views[2].dialog = invalid_dialog.views.back().dialog;
  if (encode_application(invalid_dialog)) return false;
  invalid_dialog = *project;
  invalid_dialog.views.front().dialog.presentation = DialogPresentation::side_sheet;
  if (encode_application(invalid_dialog)) return false;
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
  auto heading = std::ranges::find(invalid.views, "heading", &ApplicationView::id);
  heading->instances.push_back({76, "heading", 0, 0, {}});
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
    if (language.substr(0, 2) != "en" && (translate("Layout Lab", "Application name") == "Layout Lab" ||
        translate("Keep the current changes?", "Designer dialog keep_changes message") == "Keep the current changes?" ||
        translate("About Layout Lab", "Application about") == "About Layout Lab" ||
        translate("Open navigation", "Designer navigation") == "Open navigation" ||
        translate("Close navigation", "Designer navigation") == "Close navigation")) {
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
