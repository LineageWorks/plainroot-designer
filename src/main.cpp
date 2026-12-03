#include "design_files.hpp"
#include "designer_ui.hpp"
#include "designer_ui_helpers.hpp"
#include "export_messages.hpp"
#include "lua_import.hpp"
#include "mcp_local.hpp"
#include "native_context.hpp"

#include <plainroot/core/log.hpp>

#include <array>
#include <cstdio>

namespace {

using namespace plainroot::designer;

int report_invalid_design(const char* message, const DesignReadIssue& issue) {
  std::fprintf(stderr, "%s\n", message);
  const auto details = design_read_issue(issue);
  if (!details.empty()) std::fprintf(stderr, "%s\n", details.c_str());
  return 1;
}

void usage(FILE* stream) {
  std::fprintf(stream, "%s\n", _("Usage: plainroot-designer [DESIGN]\n"
      "       plainroot-designer --export-cpp DESIGN OUTPUT\n"
      "       plainroot-designer --export-lua DESIGN OUTPUT"));
  std::fputs("       plainroot-designer --export-application PROJECT NEW_DIRECTORY\n"
             "       plainroot-designer --export-application-file PROJECT FILE OUTPUT\n", stream);
  std::fprintf(stream, "%s\n", _("       plainroot-designer --regenerate-application PROJECT DIRECTORY\n"
      "       plainroot-designer --check-application-export PROJECT DIRECTORY [--without-messages]"));
  std::fprintf(stream, "%s\n", _("       plainroot-designer --import-lua PROJECT RELATIVE_VIEW NEW_DIRECTORY"));
  std::fprintf(stream, "%s\n", _("       plainroot-designer --import-cpp PROJECT RELATIVE_VIEW [FUNCTION] NEW_DIRECTORY"));
  std::fprintf(stream, "%s\n", _("       Append --with-code to either import command to include C++ and Lua with the report."));
  std::fprintf(stream, "%s\n", _("       plainroot-designer --agent-socket SOCKET [DESIGN]\n"
                                  "       plainroot-designer --mcp-stdio SOCKET"));
}

int import_cpp(const char* project, const char* relative_view, const char* output,
               ImportBundleContents contents, std::string_view function = {}) {
  if (!cpp_import_available()) {
    std::fprintf(stderr, "%s\n", cpp_import_error(CppImportError::unavailable));
    return 1;
  }
  const auto bytes = is_cpp_view_path(relative_view) ? read_project_view(project, relative_view) : std::nullopt;
  if (!bytes) {
    std::fprintf(stderr, "%s\n", _("Choose a readable C++ view inside the selected project."));
    return 1;
  }
  const auto result = import_cpp_view(*bytes, relative_view, function);
  if (!result.view) {
    std::fprintf(stderr, "%s\n", cpp_import_error(result.error));
    return 1;
  }
  const auto bundle = import_bundle(*result.view, contents);
  if (bundle && write_application_bundle(output, *bundle)) return 0;
  std::fprintf(stderr, "%s\n", _("Could not write the import. Choose a new directory."));
  return 1;
}

int import_view(const char* project, const char* relative_view, const char* output,
                ImportBundleContents contents) {
  const auto bytes = std::string_view(relative_view).ends_with(".ui.lua")
      ? read_project_view(project, relative_view) : std::nullopt;
  if (!bytes) {
    std::fprintf(stderr, "%s\n", _("Choose a readable .ui.lua view inside the selected project."));
    return 1;
  }
  const auto imported = import_lua_view(*bytes, relative_view);
  const auto bundle = imported ? import_bundle(*imported, contents) : std::nullopt;
  if (!bundle) {
    std::fprintf(stderr, "%s\n", _("The file does not contain a supported literal Lua view."));
    return 1;
  }
  if (write_application_bundle(output, *bundle)) return 0;
  std::fprintf(stderr, "%s\n", _("Could not write the import. Choose a new directory."));
  return 1;
}

int export_application(std::string_view source, std::string_view output,
                       std::string_view member = {}) {
  const auto bytes = read_design_file(source);
  DesignReadIssue issue;
  const auto project = bytes ? decode_application(*bytes, &issue) : std::nullopt;
  const auto bundle = project ? generate_application(*project) : std::nullopt;
  if (!bundle) return report_invalid_design(_("Could not open a valid application project."), issue);
  if (member.empty()) {
    if (write_application_bundle(output, *bundle)) return 0;
  } else {
    const auto entry = bundle->find(std::string(member));
    if (entry == bundle->end()) {
      std::fprintf(stderr, "%s\n", _("The application project does not generate the requested file."));
      return 1;
    }
    if (!same_file(source, output) &&
        write_design_file(output, entry->second) == PLAINROOT_CORE_FS_OK) return 0;
  }
  std::fprintf(stderr, "%s\n", _("Could not export the application. Choose a new directory for a bundle."));
  return 1;
}

int export_view(std::string_view target, std::string_view source, std::string_view output) {
  if (same_file(source, output)) {
    std::fprintf(stderr, "%s\n", _("Choose a different file for generated code."));
    return 1;
  }
  const auto bytes = read_design_file(source);
  DesignReadIssue issue;
  const auto document = bytes ? decode_document(*bytes, &issue) : std::nullopt;
  if (!document) return report_invalid_design(_("Could not open a valid design document."), issue);
  const auto sources = generate_views(*document);
  const auto result = sources ? write_design_file(output,
      target == "--export-lua" ? sources->lua : sources->cpp) : PLAINROOT_CORE_FS_INVALID_ARGUMENT;
  if (result == PLAINROOT_CORE_FS_OK) return 0;
  std::fprintf(stderr, "%s\n", result == PLAINROOT_CORE_FS_COMMITTED_NOT_DURABLE
      ? _("File written. Disk durability could not be confirmed.") : _("Could not export code."));
  return 1;
}

int managed_application_export(std::string_view source, std::string_view output, bool check, bool ignore_messages) {
  const auto bytes = read_design_file(source);
  DesignReadIssue issue;
  const auto project = bytes ? decode_application(*bytes, &issue) : std::nullopt;
  const auto bundle = project ? generate_application(*project) : std::nullopt;
  if (!bundle) return report_invalid_design(_("Could not open a valid application project."), issue);
  const auto result = check ? check_application_export(output, *bundle, ignore_messages)
                            : regenerate_application_export(output, *bundle);
  if (result.state == ExportState::written || result.state == ExportState::current) return 0;
  std::fprintf(stderr, "%s\n", export_status(result.state));
  const auto details = export_details(result);
  if (!details.empty()) std::fprintf(stderr, "%s\n", details.c_str());
  return 1;
}

int run_designer(const char* path, const char* socket_path = nullptr) {
  const char* language = plainroot_i18n_language_tag_v1();
  const auto direction = plainroot_i18n_get_layout_direction_for_tag_v1(language) ==
      PLAINROOT_I18N_LAYOUT_DIRECTION_RTL ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR;
  const std::unique_ptr<plainroot_ui_context, decltype(&plainroot_ui_context_destroy)> context(
      create_context(language, direction), plainroot_ui_context_destroy);
  if (!context) {
    std::fprintf(stderr, "%s\n", _("Could not initialize the design window."));
    return 1;
  }
  DesignerUi ui(context.get(), direction, language);
  if (!ui.build()) {
    std::fprintf(stderr, "%s\n", _("Could not initialize the design window."));
    return 1;
  }

  std::array<char, 512> error{};
  plainroot_toolkit_application_options_v1 app_options{};
  app_options.struct_size = sizeof(app_options);
  const std::unique_ptr<plainroot_toolkit_application, decltype(&plainroot_toolkit_application_destroy)>
      application(plainroot_toolkit_application_create_v1(&app_options, error.data(), error.size()),
                  plainroot_toolkit_application_destroy);
  if (!application) {
    std::fprintf(stderr, "%s\n", error.data());
    return 1;
  }

  plainroot_toolkit_window_options_v1 options{};
  options.struct_size = sizeof(options);
  options.title = _("Plainroot Designer");
  plainroot_toolkit_about_info_v1 about{};
  about.struct_size = sizeof(about);
  about.application_name_utf8 = options.title;
  about.application_name_length = text_length(about.application_name_utf8);
  about.version_utf8 = PLAINROOT_DESIGNER_VERSION;
  about.version_length = text_length(about.version_utf8);
  about.summary_utf8 = _("Design and preview native Plainroot Toolkit layouts.");
  about.summary_length = text_length(about.summary_utf8);
  if (plainroot_toolkit_application_set_about_info_v1(application.get(), &about,
        error.data(), error.size()) != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "%s\n", error.data());
    return 1;
  }
  options.app_id = "org.plainroot.designer";
  options.initial_width = 1200;
  options.initial_height = 780;
  options.minimum_width = 320;
  options.minimum_height = 420;
  options.ui_context = context.get();
  plainroot_toolkit_window* window = nullptr;
  if (plainroot_toolkit_window_create_v1(application.get(), &options, DesignerUi::close_requested,
      &ui, &window, error.data(), error.size()) != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "%s\n", error.data());
    return 1;
  }
  if (ui.set_window(window, application.get()) != PLAINROOT_TOOLKIT_RESULT_OK) {
    (void)plainroot_toolkit_window_destroy(window);
    std::fprintf(stderr, "%s\n", _("Could not initialize the design window."));
    return 1;
  }
  std::unique_ptr<LocalMcp> agent;
  if (socket_path) {
    agent = std::make_unique<LocalMcp>(socket_path, application.get(),
        [&ui](std::string_view request) { return ui.agent_message(request); });
    if (!agent->ready()) {
      std::fprintf(stderr, "%s\n", _("Could not start the Designer agent socket. Choose a new path in a private directory."));
      (void)plainroot_toolkit_window_destroy(window);
      return 1;
    }
    ui.enable_agent();
  }
  if (path) ui.open(path);
  ui.enable_recovery(!path);
  const auto result = plainroot_toolkit_application_run_v1(application.get(), error.data(), error.size());
  agent.reset();
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) std::fprintf(stderr, "%s\n", error.data());
  (void)plainroot_toolkit_window_destroy(window);
  return result == PLAINROOT_TOOLKIT_RESULT_OK ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  std::string error;
  if (plainroot::core::logging::configure({"plainroot-designer", PLAINROOT_LOG_LEVEL_INFO},
      &error) != PLAINROOT_LOG_RESULT_OK) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
  }
  struct Logging { ~Logging() { plainroot::core::logging::shutdown(); } } logging;
  std::array<char, 512> i18n_error{};
  plainroot_i18n_options_v1 options{};
  options.struct_size = sizeof(options);
  if (plainroot_i18n_initialize_v1(&options, i18n_error.data(), i18n_error.size()) !=
          PLAINROOT_I18N_RESULT_OK ||
      plainroot_i18n_bind_domain_v1("plainroot-designer", nullptr, i18n_error.data(),
          i18n_error.size()) != PLAINROOT_I18N_RESULT_OK) {
    std::fprintf(stderr, "%s\n", i18n_error.data());
    return 1;
  }

  const std::string_view command = argc > 1 ? argv[1] : "";
  if (argc == 3 && command == "--mcp-stdio") return mcp_stdio(argv[2]);
  if ((argc == 3 || argc == 4) && command == "--agent-socket")
    return run_designer(argc == 4 ? argv[3] : nullptr, argv[2]);
  if (argc == 2 && (command == "--help" || command == "-h")) {
    usage(stdout);
    return 0;
  }
  if (argc == 4 && (command == "--export-cpp" || command == "--export-lua"))
    return export_view(command, argv[2], argv[3]);
  if (argc == 4 && command == "--export-application")
    return export_application(argv[2], argv[3]);
  if (argc == 4 && command == "--regenerate-application")
    return managed_application_export(argv[2], argv[3], false, false);
  if (command == "--check-application-export" &&
      (argc == 4 || (argc == 5 && std::string_view(argv[4]) == "--without-messages")))
    return managed_application_export(argv[2], argv[3], true, argc == 5);
  if (argc == 5 && command == "--export-application-file" && argv[3][0])
    return export_application(argv[2], argv[4], argv[3]);
  if (command == "--import-lua" || command == "--import-cpp") {
    const bool with_code = argc > 5 && std::string_view(argv[argc - 1]) == "--with-code";
    const int arguments = argc - (with_code ? 1 : 0);
    const auto contents = with_code ? ImportBundleContents::design_and_code : ImportBundleContents::design;
    if (arguments == 5)
      return command == "--import-lua" ? import_view(argv[2], argv[3], argv[4], contents)
                                      : import_cpp(argv[2], argv[3], argv[4], contents);
    if (arguments == 6 && command == "--import-cpp" && argv[4][0])
      return import_cpp(argv[2], argv[3], argv[5], contents, argv[4]);
  }
  if (argc == 1 || (argc == 2 && !command.starts_with('-')))
    return run_designer(argc == 2 ? argv[1] : nullptr);
  usage(stderr);
  return 2;
}
