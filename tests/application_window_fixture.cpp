#include "application_window_fixture.hpp"
#include "ui_fixture.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/ui/accessibility.h>
#include <plainroot/ui/motion.h>

#include <array>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <vector>

namespace {

struct Operations {
  plainroot_ui_context* context;
  plainroot_ui_widget* dialog;
  const FixtureAbout* about;
  bool passed = false;
  bool chooser_cancelled = false;
};

bool has_modal(plainroot_ui_context* context) {
  std::uint8_t modal = 0;
  return plainroot_ui_context_has_modal_v1(context, &modal) == PLAINROOT_UI_RESULT_OK && modal;
}

bool settle_modal(plainroot_ui_context* context) {
  return !has_modal(context) ||
      plainroot_ui_context_dismiss_modal_immediately_v1(context) == PLAINROOT_UI_RESULT_OK;
}

bool present_about(Operations& state, plainroot_toolkit_window* window) {
  const auto& text = *state.about;
  plainroot_toolkit_about_dialog_options_v1 about{};
  about.struct_size = sizeof(about);
  about.text_direction = plainroot_i18n_get_layout_direction_for_tag_v1(plainroot_i18n_language_tag_v1()) ==
      PLAINROOT_I18N_LAYOUT_DIRECTION_RTL ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR;
  about.title_utf8 = text.title.c_str();
  about.title_length = text.title.size();
  about.version_label_utf8 = text.version_label.c_str();
  about.version_label_length = text.version_label.size();
  about.credits_heading_utf8 = text.credits_heading.c_str();
  about.credits_heading_length = text.credits_heading.size();
  about.close_action_utf8 = text.close_label.c_str();
  about.close_action_length = text.close_label.size();
  plainroot_toolkit_window_state_v1 dimensions{};
  dimensions.struct_size = sizeof(dimensions);
  const plainroot_ui_widget* surface = nullptr;
  if (plainroot_toolkit_window_get_state(window, &dimensions) != PLAINROOT_TOOLKIT_RESULT_OK ||
      plainroot_ui_context_accessible_surface_v1(state.context, 0, &surface) != PLAINROOT_UI_RESULT_OK) return false;
  const auto field = plainroot_i18n_pgettext_v1("plainroot-designer-fixture", "Designer widget 1", "Draft name");
  const auto* focused = fixture::named(surface, field, PLAINROOT_UI_WIDGET_TEXT_FIELD);
  if (!focused || !fixture::activate(surface, field, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS, PLAINROOT_UI_WIDGET_TEXT_FIELD))
    return false;
  const auto layout = [&] { return fixture::layout(state.context, dimensions.width, dimensions.height); };
  const auto restored = [&] {
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    return plainroot_ui_widget_accessibility_v1(focused, &info) == PLAINROOT_UI_RESULT_OK &&
        (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED);
  };
  std::string credit_text;
  for (const auto& [role, name] : text.credits) {
    if (!credit_text.empty()) credit_text += '\n';
    credit_text += role + ": " + name;
  }
  if (plainroot_toolkit_window_show_about_dialog_v1(window, &about) != PLAINROOT_TOOLKIT_RESULT_OK ||
      !has_modal(state.context) || !layout() ||
      plainroot_ui_context_accessible_surface_v1(state.context, 0, &surface) != PLAINROOT_UI_RESULT_OK ||
      !fixture::named(surface, text.title, PLAINROOT_UI_WIDGET_LABEL) ||
      !fixture::named(surface, text.name, PLAINROOT_UI_WIDGET_IMAGE) ||
      !fixture::named(surface, text.version_label + " " + text.version, PLAINROOT_UI_WIDGET_LABEL) ||
      !fixture::named(surface, text.credits_heading, PLAINROOT_UI_WIDGET_LABEL) ||
      !fixture::named(surface, text.summary, PLAINROOT_UI_WIDGET_RICH_TEXT) ||
      !fixture::named(surface, credit_text, PLAINROOT_UI_WIDGET_RICH_TEXT) ||
      !fixture::activate(surface, text.close_label, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT, PLAINROOT_UI_WIDGET_BUTTON) ||
      !settle_modal(state.context) || !layout() || !restored()) {
    std::cerr << "About presentation or dismissal failed\n";
    return false;
  }
  const plainroot_ui_event_v1 escape{sizeof(escape), PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_KEY_ESCAPE, 0, 0, 0};
  return plainroot_toolkit_window_show_about_dialog_v1(window, &about) == PLAINROOT_TOOLKIT_RESULT_OK && layout() &&
      plainroot_ui_context_handle_event_v1(state.context, &escape) == PLAINROOT_UI_RESULT_OK &&
      settle_modal(state.context) && layout() && restored();
}

bool present(Operations& state, plainroot_toolkit_window* window) {
  if (!present_about(state, window)) return false;
  plainroot_toolkit_sheet_options_v1 options{};
  options.struct_size = sizeof(options);
  options.dismiss_on_escape = 1;
  if (plainroot_toolkit_window_show_side_sheet_v1(window, state.dialog, &options) !=
          PLAINROOT_TOOLKIT_RESULT_OK || !has_modal(state.context) ||
      plainroot_toolkit_window_dismiss_sheet_v1(window) != PLAINROOT_TOOLKIT_RESULT_OK ||
      !settle_modal(state.context)) {
    std::cerr << "Generated dialog presentation or dismissal failed\n";
    return false;
  }

  plainroot_toolkit_file_chooser_options_v1 chooser{};
  chooser.struct_size = sizeof(chooser);
  chooser.mode = PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES;
  chooser.title_utf8 = "Choose a file";
  chooser.title_length = 13;
  const auto closed = [](void* data, plainroot_toolkit_window*, plainroot_toolkit_file_chooser_result_v1 result,
      const plainroot_toolkit_file_selection_v1*, std::uint32_t count, const char*) {
    static_cast<Operations*>(data)->chooser_cancelled = result == PLAINROOT_TOOLKIT_FILE_CHOOSER_CANCELLED &&
                                                        count == 0;
  };
  if (plainroot_toolkit_window_show_file_chooser_v1(window, &chooser, closed, &state) !=
          PLAINROOT_TOOLKIT_RESULT_OK ||
      plainroot_toolkit_window_cancel_file_chooser_v1(window) != PLAINROOT_TOOLKIT_RESULT_OK ||
      !state.chooser_cancelled) {
    std::cerr << "FileChooser cancellation failed\n";
    return false;
  }
  return true;
}

bool register_shortcuts(plainroot_toolkit_application* application, plainroot_toolkit_window* window,
                        const std::vector<FixtureShortcut>& shortcuts) {
  std::array<std::vector<plainroot_toolkit_shortcut_v1>, 3> scopes;
  for (const auto& shortcut : shortcuts) {
    const auto scope = shortcut.scope == "application" ? 0 : shortcut.scope == "window" ? 1 : 2;
    plainroot_toolkit_shortcut_v1 entry{};
    entry.struct_size = sizeof(entry);
    entry.action_id = shortcut.command.data();
    entry.description = shortcut.command.data();
    entry.callback = [](void*, plainroot_toolkit_application*, plainroot_toolkit_window*, const char*) {};
    if (plainroot_toolkit_shortcut_parse_v1(shortcut.chord.data(), &entry.key, &entry.modifiers) !=
        PLAINROOT_TOOLKIT_RESULT_OK) return false;
    scopes[scope].push_back(entry);
  }
  return plainroot_toolkit_application_set_shortcuts_v1(application, scopes[0].data(), scopes[0].size()) ==
          PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_window_set_shortcuts_v1(window, scopes[1].data(), scopes[1].size()) ==
          PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_window_set_modal_shortcuts_v1(window, scopes[2].data(), scopes[2].size()) ==
          PLAINROOT_TOOLKIT_RESULT_OK;
}

}  // namespace

bool run_application_window_fixture(plainroot_ui_context* context,
    plainroot_toolkit_navigation_host* navigation, plainroot_ui_widget* dialog, const FixtureApplication& fixture) {
  if (!std::getenv("PLAINROOT_DESIGNER_WINDOW_FIXTURE")) return true;
  const auto& metadata = fixture.about;
  Operations state{context, dialog, &metadata};

  std::array<char, 512> error{};
  plainroot_toolkit_application_options_v1 app_options{};
  app_options.struct_size = sizeof(app_options);
  const std::unique_ptr<plainroot_toolkit_application, decltype(&plainroot_toolkit_application_destroy)>
      application(plainroot_toolkit_application_create_v1(&app_options, error.data(), error.size()),
                  plainroot_toolkit_application_destroy);
  if (!application) {
    std::cerr << error.data() << '\n';
    return false;
  }

  plainroot_toolkit_about_info_v1 about{};
  about.struct_size = sizeof(about);
  about.application_name_utf8 = metadata.name.c_str();
  about.application_name_length = metadata.name.size();
  about.version_utf8 = metadata.version.c_str();
  about.version_length = metadata.version.size();
  about.summary_utf8 = metadata.summary.c_str();
  about.summary_length = metadata.summary.size();
  std::vector<plainroot_toolkit_about_credit_v1> credits;
  for (const auto& [role, name] : metadata.credits)
    credits.push_back({sizeof(plainroot_toolkit_about_credit_v1), role.data(), static_cast<std::uint32_t>(role.size()),
        name.data(), static_cast<std::uint32_t>(name.size())});
  about.credits = credits.data();
  about.credit_count = credits.size();
  constexpr std::array<std::uint8_t, 4> pixel{0x73, 0xa7, 0x65, 0xff};
  const plainroot_toolkit_image_data_v1 logo{sizeof(logo), 1, 1, pixel.size(), pixel.data(), pixel.size()};
  if (metadata.logo_resource == "layout_lab_logo") about.logo_rgba8 = &logo;

  plainroot_toolkit_window_options_v1 options{};
  options.struct_size = sizeof(options);
  options.app_id = fixture.id.c_str();
  options.title = metadata.name.c_str();
  options.initial_width = 768;
  options.initial_height = 768;
  options.ui_context = context;
  plainroot_toolkit_window* window = nullptr;
  if (plainroot_toolkit_application_set_about_info_v1(application.get(), &about, error.data(), error.size()) !=
          PLAINROOT_TOOLKIT_RESULT_OK ||
      plainroot_toolkit_window_create_v1(application.get(), &options, nullptr, nullptr, &window,
          error.data(), error.size()) != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::cerr << error.data() << '\n';
    return false;
  }

  const plainroot_toolkit_navigation_adaptive_options_v1 adaptive{
      sizeof(adaptive), "Open navigation", 15, "Close navigation", 16};
  const auto first_frame = [](void* data, plainroot_toolkit_window* window) {
    auto& state = *static_cast<Operations*>(data);
    state.passed = present(state, window);
    (void)plainroot_toolkit_window_request_close(window);
  };
  const bool ready = register_shortcuts(application.get(), window, fixture.shortcuts) &&
      plainroot_toolkit_navigation_host_set_adaptive_v1(navigation, &adaptive) == PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_navigation_host_attach_window_v1(navigation, window) == PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_window_set_first_frame_callback_v1(window, first_frame, &state) ==
          PLAINROOT_TOOLKIT_RESULT_OK;
  const bool ran = ready && plainroot_toolkit_application_run_v1(application.get(), error.data(), error.size()) ==
                             PLAINROOT_TOOLKIT_RESULT_OK;
  const auto destroyed = plainroot_toolkit_window_destroy(window);
  if (!ran && error[0]) std::cerr << error.data() << '\n';
  const bool passed = ran && destroyed == PLAINROOT_TOOLKIT_RESULT_OK && state.passed;
  if (passed) std::cout << "About, generated dialog, shortcut registration and chooser cancellation passed\n";
  return passed;
}
