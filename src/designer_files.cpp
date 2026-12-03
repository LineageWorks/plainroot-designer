#include "designer_ui.hpp"

#include "design_files.hpp"
#include "designer_ui_helpers.hpp"
#include "export_messages.hpp"
#include "settings_example.hpp"

#include <plainroot/core/filesystem.hpp>
#include <glib.h>

#include <filesystem>
#include <utility>

namespace plainroot::designer {

void DesignerUi::reset_document(bool open) {
  replace_document({}, open);
  status(refresh() ? (open ? _("New design") : _("Design closed."))
                   : _("Could not update the design view."));
}

void DesignerUi::replace_document(Document design, bool open) {
  forget_recovery();
  clear_document_problems();
  reset_image_previews();
  dismiss_sheet(false);
  property_widget_ = 0;
  action_selection_ = 0;
  document_open_ = open;
  project_.reset();
  imported_.reset();
  saved_document_ = design;
  history_.reset(std::move(design));
  saved_bytes_.clear();
  path_.clear();
  selection_ = 0;
  outline_collapsed_.clear();
  sync_agent_document(true);
}

void DesignerUi::open_settings_example() {
  auto design = decode_document(settings_example);
  if (!design) {
    status(_("Could not open the Settings example."));
    return;
  }
  replace_document(std::move(*design), true);
  status(refresh() && switch_to_preview() ? _("Settings example opened.") : _("Could not update the design view."));
}

void DesignerUi::open(std::string path) {
  const auto bytes = read_design_file(path);
  DesignReadIssue document_issue;
  DesignReadIssue application_issue;
  auto design = bytes ? decode_document(*bytes, &document_issue) : std::nullopt;
  auto application = !design && bytes ? decode_application(*bytes, &application_issue) : std::nullopt;
  if (!design && !application) {
    const auto details = design_read_issue(document_issue.node ? document_issue : application_issue);
    status(details.empty() ? _("Could not open a valid design document.") : details);
    return;
  }
  forget_recovery();
  clear_document_problems();
  reset_image_previews();
  dismiss_sheet(false);
  property_widget_ = 0;
  action_selection_ = 0;
  imported_.reset();
  saved_bytes_ = *bytes;
  path_ = std::move(path);
  document_open_ = true;
  selection_ = 0;
  outline_collapsed_.clear();
  if (application) load_project(std::move(*application), true);
  else {
    project_.reset();
    saved_document_ = *design;
    history_.reset(std::move(*design));
  }
  sync_agent_document(true);
  if (!refresh()) {
    status(_("Could not update the design view."));
    return;
  }
  if (history_.document().nodes.empty() && preview_visible())
    (void)plainroot_ui_widget_accessibility_perform_action_v1(
        buttons_[static_cast<std::size_t>(Command::open_palette)], PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  status(_("Design opened."));
}

void DesignerUi::save_to(std::string path, bool compare_saved) {
  if (compare_saved || same_file(path_, path)) {
    const auto current = read_design_file(path);
    if (!current || *current != saved_bytes_) {
      status(_("Design changed on disk. Use Save As to keep your edits."));
      return;
    }
  }
  const auto bytes = encode_current();
  const auto result = bytes ? write_design_file(path, *bytes) : PLAINROOT_CORE_FS_INVALID_ARGUMENT;
  if (result != PLAINROOT_CORE_FS_OK && result != PLAINROOT_CORE_FS_COMMITTED_NOT_DURABLE) {
    status(_("Could not save the design."));
    return;
  }
  saved_document_ = history_.document();
  if (project_) project_->saved = *bytes;
  saved_bytes_ = *bytes;
  path_ = std::move(path);
  if (result == PLAINROOT_CORE_FS_OK) forget_recovery(true);
  else retain_recovery_ = true;
  update_title();
  status(result == PLAINROOT_CORE_FS_OK ? _("Design saved.")
      : _("File written. Disk durability could not be confirmed."));
}

void DesignerUi::export_application_to(std::string_view parent) {
  const auto bundle = project_ ? generate_application(project_->design) : std::nullopt;
  if (!bundle) {
    show_export_problem(_("Could not open a valid application project."), Problem::Destination::application_export);
    return;
  }
  const auto directory = std::filesystem::path(parent) / "generated";
  const auto result = regenerate_application_export(directory.string(), *bundle);
  const std::string_view title = export_status(result.state);
  if (result.state == ExportState::current || result.state == ExportState::written) {
    export_problem_.reset();
    status(title);
  } else {
    show_export_problem(title, Problem::Destination::application_export);
  }
  if (!window_ || result.state == ExportState::current || result.state == ExportState::written ||
      result.state == ExportState::not_durable) return;

  auto message = export_details(result, 20);
  if (!message.empty()) message += "\n\n";
  message += _("Review the export folder or choose a different destination.");
  const std::string_view close = _("Close");
  plainroot_toolkit_dialog_options_v1 options{};
  options.struct_size = sizeof(options);
  options.title_utf8 = title.data();
  options.title_length = text_length(title);
  options.message_utf8 = message.data();
  options.message_length = text_length(message);
  options.primary_action_utf8 = close.data();
  options.primary_action_length = text_length(close);
  options.text_direction = text_direction_;
  options.dismiss_on_escape = 1;
  (void)plainroot_toolkit_window_show_alert_dialog_v1(window_, &options);
}

void DesignerUi::choose_import(ImportLanguage language) {
  if (chooser_ != Chooser::none) return;
  import_language_ = language;
  choose(Chooser::import_project);
}

void DesignerUi::choose(Chooser action) {
  if (!window_ || chooser_ != Chooser::none) return;
  plainroot_toolkit_file_chooser_options_v1 options{};
  options.struct_size = sizeof(options);
  const char* lua_patterns[]{"*.ui.lua"};
  const std::string_view lua_filter = _("Plainroot Lua views");
  const plainroot_toolkit_file_chooser_filter_v1 lua{
      sizeof(lua), lua_filter.data(), text_length(lua_filter), lua_patterns, std::size(lua_patterns)};
  const char* cpp_patterns[]{"*.cpp", "*.cc", "*.cxx", "*.hpp", "*.h"};
  const std::string_view cpp_filter = _("C++ source and headers");
  const plainroot_toolkit_file_chooser_filter_v1 cpp{
      sizeof(cpp), cpp_filter.data(), text_length(cpp_filter), cpp_patterns, std::size(cpp_patterns)};
  const char* png_patterns[]{"*.png"};
  const plainroot_toolkit_file_chooser_filter_v1 png{sizeof(png), "PNG", 3, png_patterns, std::size(png_patterns)};
  if (action == Chooser::application || action == Chooser::import_project ||
      action == Chooser::import_copy || action == Chooser::import_code) {
    options.mode = PLAINROOT_TOOLKIT_FILE_CHOOSER_SELECT_FOLDER;
    options.title_utf8 = action == Chooser::application ? _("Choose an application export folder") :
        action == Chooser::import_project ? _("Choose the source project folder") : _("Choose an import export folder");
  } else if (action == Chooser::open || action == Chooser::import_view || action == Chooser::image_preview ||
             action == Chooser::compare_cpp || action == Chooser::compare_lua) {
    options.mode = PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES;
    const bool import_cpp = import_language_ == ImportLanguage::cpp;
    options.title_utf8 = action == Chooser::open ? _("Open design") :
        action == Chooser::image_preview ? _("Choose a preview image") :
        action == Chooser::compare_cpp || action == Chooser::compare_lua ? _("Choose a file to compare") :
        import_cpp ? _("Choose a C++ view to import") : _("Choose a Lua view to import");
    if (action == Chooser::import_view) {
      options.initial_folder_bytes = chosen_import_project_.data();
      options.initial_folder_length = text_length(chosen_import_project_);
      options.filters = import_cpp ? &cpp : &lua;
      options.filter_count = 1;
    }
  } else {
    options.mode = PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE;
    options.title_utf8 = action == Chooser::save ? _("Save design")
        : action == Chooser::blueprint_png ? _("Export Blueprint as PNG…") : _("Export generated code");
    options.suggested_name_utf8 = action == Chooser::save ? "design.json"
        : action == Chooser::blueprint_png ? "blueprint.png" : action == Chooser::lua ? "view.ui.lua" : "view.hpp";
    options.suggested_name_length = text_length(options.suggested_name_utf8);
    if (action == Chooser::blueprint_png) {
      options.filters = &png;
      options.filter_count = 1;
    }
  }
  options.title_length = text_length(options.title_utf8);
  chooser_ = action;
  if (plainroot_toolkit_window_show_file_chooser_v1(window_, &options, chooser_closed, this) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    chooser_ = Chooser::none;
    status(_("Could not open the file chooser."));
  }
}

void DesignerUi::chooser_closed(void* data, plainroot_toolkit_window*,
    plainroot_toolkit_file_chooser_result_v1 result,
    const plainroot_toolkit_file_selection_v1* choices, std::uint32_t count, const char*) {
  auto& self = *static_cast<DesignerUi*>(data);
  const auto action = std::exchange(self.chooser_, Chooser::none);
  const auto blueprint = action == Chooser::blueprint_png
      ? std::exchange(self.pending_blueprint_png_, {}) : std::vector<std::byte>{};
  const auto project = action == Chooser::import_view ?
      std::exchange(self.chosen_import_project_, {}) : std::string{};
  if (result == PLAINROOT_TOOLKIT_FILE_CHOOSER_CANCELLED) {
    if (action == Chooser::image_preview) self.pending_image_resource_.clear();
    return;
  }
  if (result != PLAINROOT_TOOLKIT_FILE_CHOOSER_ACCEPTED || !choices || count != 1 ||
      !choices[0].local_path_bytes || choices[0].local_path_length == 0) {
    if (action == Chooser::image_preview) self.pending_image_resource_.clear();
    self.status(_("The file chooser could not provide a local path."));
    return;
  }
  std::string path(choices[0].local_path_bytes, choices[0].local_path_length);
  switch (action) {
    case Chooser::open: self.open(std::move(path)); break;
    case Chooser::image_preview: self.load_image_preview(std::move(path)); break;
    case Chooser::blueprint_png: {
      const auto extension = std::filesystem::path(path).extension().string();
      if (g_ascii_strcasecmp(extension.c_str(), ".png") != 0) {
        self.status(_("Choose a filename ending in .png."));
        break;
      }
      const bool saved = !blueprint.empty() && !same_file(path, self.path_) &&
          plainroot::core::filesystem::write_bytes(path, blueprint, {
              PLAINROOT_CORE_FS_WRITE_PRESERVE_PERMISSIONS | PLAINROOT_CORE_FS_WRITE_DURABLE}) == PLAINROOT_CORE_FS_OK;
      self.status(saved ? _("Blueprint image exported.") : _("Could not export the Blueprint image."));
      break;
    }
    case Chooser::save: self.save_to(std::move(path), false); break;
    case Chooser::import_project:
      self.chosen_import_project_ = std::move(path);
      self.choose(Chooser::import_view);
      if (self.chooser_ == Chooser::none) self.chosen_import_project_.clear();
      break;
    case Chooser::import_view: {
      const auto relative = std::filesystem::path(path).lexically_relative(project).string();
      self.import_source(project, relative, self.import_language_);
      break;
    }
    case Chooser::import_copy: self.write_import_copy(path, ImportBundleContents::design); break;
    case Chooser::import_code: self.write_import_copy(path, ImportBundleContents::design_and_code); break;
    case Chooser::cpp:
    case Chooser::lua:
    case Chooser::compare_cpp:
    case Chooser::compare_lua: self.export_to(path, action); break;
    case Chooser::application: self.export_application_to(path); break;
    case Chooser::none: break;
  }
}

void DesignerUi::confirm_discard(Command continuation) {
  confirm_discard_action(_("Discard unsaved changes?"),
      has_property_draft() ? _("Apply property edits and save the design to keep your changes.")
                           : _("Save the design to keep your changes."),
      _("Cancel"), [this, continuation](bool confirmed) {
        if (!confirmed) return;
        switch (continuation) {
          case Command::new_document: reset_document(true); break;
          case Command::new_application: new_application(); break;
          case Command::open: choose(Chooser::open); break;
          case Command::open_settings_example: open_settings_example(); break;
          case Command::import_lua_view: choose_import(ImportLanguage::lua); break;
          case Command::import_cpp_view: choose_import(ImportLanguage::cpp); break;
          case Command::close_document: reset_document(false); break;
          case Command::exit:
            forget_recovery(true);
            (void)plainroot_toolkit_window_request_close(window_);
            break;
          default: break;
        }
      });
}

void DesignerUi::confirm_discard_action(const char* title, const char* message, const char* cancel,
                                       std::function<void(bool)> continuation) {
  if (!window_ || after_discard_) return;
  plainroot_toolkit_dialog_options_v1 options{};
  options.struct_size = sizeof(options);
  options.title_utf8 = title;
  options.title_length = text_length(options.title_utf8);
  options.message_utf8 = message;
  options.message_length = text_length(options.message_utf8);
  options.primary_action_utf8 = _("Discard");
  options.primary_action_length = text_length(options.primary_action_utf8);
  options.secondary_action_utf8 = cancel;
  options.secondary_action_length = text_length(options.secondary_action_utf8);
  options.text_direction = text_direction_;
  options.dismiss_on_escape = 1;
  options.primary_action = discard;
  options.dismissed = dialog_closed;
  options.user_data = this;
  discard_confirmed_ = false;
  after_discard_ = std::move(continuation);
  if (plainroot_toolkit_window_show_confirmation_dialog_v1(window_, &options) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    after_discard_ = {};
    status(_("Could not show the unsaved changes dialog."));
  }
}

void DesignerUi::discard(void* data, plainroot_toolkit_window*) {
  static_cast<DesignerUi*>(data)->discard_confirmed_ = true;
}

void DesignerUi::dialog_closed(void* data, plainroot_toolkit_window*,
                               plainroot_toolkit_dialog_dismiss_reason_v1) {
  auto& self = *static_cast<DesignerUi*>(data);
  const auto action = std::exchange(self.after_discard_, {});
  const bool confirmed = std::exchange(self.discard_confirmed_, false);
  if (action) action(confirmed);
}

int DesignerUi::close_requested(void* data, plainroot_toolkit_window*) {
  auto& self = *static_cast<DesignerUi*>(data);
  if (!self.has_unsaved_changes()) return 1;
  self.confirm_discard(Command::exit);
  return 0;
}

}  // namespace plainroot::designer
