#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <gio/gio.h>
#include <plainroot/image/image.h>

#include <cstdio>
#include <filesystem>
#include <unistd.h>

namespace plainroot::designer {
namespace {

std::string hyprland_controller() {
  const char* instance = g_getenv("HYPRLAND_INSTANCE_SIGNATURE");
  if (!instance || !*instance) return {};
  const std::filesystem::path name(instance);
  if (name != name.filename() || name == "." || name == "..") return {};
  const auto socket = std::filesystem::path(g_get_user_runtime_dir()) / "hypr" / name / ".socket.sock";
  std::error_code error;
  if (!std::filesystem::is_socket(socket, error)) return {};
  g_autofree char* path = g_find_program_in_path("hyprctl");
  return path ? path : "";
}

}  // namespace

void DesignerUi::toggle_floating_mode() {
  const std::string request = "for _, window in pairs(hl.get_windows()) do if window.pid == " +
      std::to_string(getpid()) + " and window.class == 'org.plainroot.designer' then "
      "hl.dispatch(hl.dsp.window.float({action='toggle', window=window})); return end end";
  g_autoptr(GError) error = nullptr;
  g_autoptr(GSubprocess) command = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_SILENCE, &error,
      hyprctl_.c_str(), "eval", request.c_str(), nullptr);
  if (!command) {
    std::fprintf(stderr, "plainroot-designer: %s\n", error->message);
    return;
  }
  g_subprocess_wait_check_async(command, nullptr, [](GObject* process, GAsyncResult* result, gpointer) {
    g_autoptr(GError) error = nullptr;
    if (!g_subprocess_wait_check_finish(G_SUBPROCESS(process), result, &error))
      std::fprintf(stderr, "plainroot-designer: %s\n", error->message);
  }, nullptr);
}

void DesignerUi::load_window_icon() {
  float surface[4]{};
  (void)plainroot_ui_context_theme_color_v5(context_, PLAINROOT_UI_COLOR_SURFACE_V3, surface);
  const bool dark = 0.2126F * surface[0] + 0.7152F * surface[1] + 0.0722F * surface[2] < 0.5F;
  const auto relative = std::filesystem::path("icons") / (dark ? "Plainroot-Dark" : "Plainroot-Light") /
      "48x48/apps/plainroot-designer.png";
  const auto load = [&](const char* directory) {
    const auto path = std::filesystem::path(directory) / relative;
    plainroot_image* raw = nullptr;
    if (plainroot_image_load_file_v1(path.c_str(), &raw, nullptr, 0) != PLAINROOT_IMAGE_RESULT_OK) return false;
    const std::unique_ptr<plainroot_image, decltype(&plainroot_image_destroy)> image(raw, plainroot_image_destroy);
    plainroot_image_data_v1 pixels{};
    pixels.struct_size = sizeof(pixels);
    if (plainroot_image_get_data_v1(image.get(), &pixels) != PLAINROOT_IMAGE_RESULT_OK) return false;
    const plainroot_toolkit_image_data_v1 data{
        sizeof(data), pixels.width, pixels.height, pixels.row_stride, pixels.rgba, pixels.byte_count};
    plainroot_render_image_id resource{};
    if (plainroot_toolkit_window_create_image_v1(window_, &data, &resource, nullptr, 0) !=
        PLAINROOT_TOOLKIT_RESULT_OK) return false;
    if (plainroot_toolkit_app_bar_set_brand_image_v1(app_bar_.get(), resource, pixels.width, pixels.height) !=
        PLAINROOT_TOOLKIT_RESULT_OK) {
      (void)plainroot_toolkit_window_destroy_image_v1(window_, resource, nullptr, 0);
      return false;
    }
    (void)plainroot_toolkit_window_request_redraw(window_);
    return true;
  };
  if (load(g_get_user_data_dir())) return;
  for (const char* const* dir = g_get_system_data_dirs(); *dir; ++dir)
    if (load(*dir)) return;
}

bool DesignerUi::build_app_bar(plainroot_ui_widget* parent) {
  const char* title = _("Plainroot Designer");
  const char* close = _("Close Designer");
  const char* floating = _("Toggle floating mode");
  hyprctl_ = hyprland_controller();
  const plainroot_toolkit_app_bar_action_v2 actions[]{
      {sizeof(plainroot_toolkit_app_bar_action_v2), 1, PLAINROOT_UI_ICON_DESKTOP_WINDOWS,
       floating, text_length(floating), 1, [](void* data, plainroot_ui_widget*) {
         static_cast<DesignerUi*>(data)->toggle_floating_mode();
       }, this},
      {sizeof(plainroot_toolkit_app_bar_action_v2), 2, PLAINROOT_UI_ICON_CLOSE,
       close, text_length(close), 1, [](void* data, plainroot_ui_widget*) {
         static_cast<DesignerUi*>(data)->run(Command::exit);
       }, this},
  };
  plainroot_toolkit_app_bar_options_v2 options{};
  options.struct_size = sizeof(options);
  options.base = {sizeof(options.base), title, text_length(title), nullptr, 0};
  plainroot_toolkit_app_bar* bar = nullptr;
  if (plainroot_toolkit_app_bar_create_v2(context_, &options, &bar) != PLAINROOT_TOOLKIT_RESULT_OK)
    return false;
  app_bar_.reset(bar);
  const bool can_float = !hyprctl_.empty();
  if (plainroot_toolkit_app_bar_set_actions_v2(bar, nullptr, actions + (can_float ? 0 : 1),
          can_float ? 2 : 1) != PLAINROOT_TOOLKIT_RESULT_OK ||
      !add_child(parent, plainroot_toolkit_app_bar_get_widget_v1(bar))) return false;

  auto* padding = plainroot_ui_padding_create_v1(context_, 12, 0, 12, 0, 0);
  auto* menus = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, 0, 0);
  if (!add_child(parent, padding) || !add_child(padding, menus) ||
      plainroot_ui_widget_set_surface_color_role_v1(padding, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_LOW_V3) !=
          PLAINROOT_UI_RESULT_OK)
    return false;
  const auto history_button = [this](Command command, const char* text) {
    return plainroot_ui_button_create_v1(context_, text, text_length(text), 0, activated,
        &actions_[static_cast<std::size_t>(command)]);
  };
  undo_action_ = history_button(Command::undo, _("Undo"));
  redo_action_ = history_button(Command::redo, _("Redo"));
  return add_menu_anchor(menus, file_menu_, _("File")) &&
      add_menu_item(file_menu_, Command::new_document, _("New")) &&
      add_menu_item(file_menu_, Command::open, _("Open…")) &&
      add_child(file_menu_.menu, plainroot_ui_menu_separator_create_v1(context_, 0)) &&
      add_menu_item(file_menu_, Command::save, _("Save")) &&
      add_menu_item(file_menu_, Command::save_as, _("Save As…")) &&
      add_menu_item(file_menu_, Command::open_settings_example, _("Open Settings example")) &&
      add_menu_item(file_menu_, Command::export_blueprint, _("Export Blueprint as PNG…")) &&
      add_menu_item(file_menu_, Command::show_recovery, _("Recover unsaved designs…")) &&
      add_menu_item(file_menu_, Command::new_application, _("New application")) &&
      add_menu_item(file_menu_, Command::export_application, _("Export application…")) &&
      add_menu_item(file_menu_, Command::import_cpp_view, _("Import C++ view…")) &&
      add_menu_item(file_menu_, Command::import_lua_view, _("Import Lua view…")) &&
      add_menu_item(file_menu_, Command::show_import_report, _("Import report")) &&
      add_menu_item(file_menu_, Command::review_proposal, _("Review proposed edits…")) &&
      add_menu_item(file_menu_, Command::close_document, _("Close")) &&
      add_child(file_menu_.menu, plainroot_ui_menu_separator_create_v1(context_, 0)) &&
      add_menu_item(file_menu_, Command::exit, _("Exit")) &&
      add_menu_anchor(menus, edit_menu_, _("Edit")) &&
      add_menu_item(edit_menu_, Command::undo, _("Undo")) &&
      add_menu_item(edit_menu_, Command::redo, _("Redo")) &&
      add_child(edit_menu_.menu, plainroot_ui_menu_separator_create_v1(context_, 0)) &&
      add_menu_item(edit_menu_, Command::duplicate_widget, _("Duplicate widget")) &&
      add_menu_item(edit_menu_, Command::wrap_widget, _("Wrap in column")) &&
      add_menu_item(edit_menu_, Command::move_widget, _("Move widget…")) &&
      add_menu_anchor(menus, help_menu_, _("Help")) &&
      add_menu_item(help_menu_, Command::about, _("About")) &&
      add_child(menus, undo_action_) && add_child(menus, redo_action_) &&
      plainroot_ui_button_set_style_v1(undo_action_, PLAINROOT_UI_BUTTON_STYLE_TEXT) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_button_set_style_v1(redo_action_, PLAINROOT_UI_BUTTON_STYLE_TEXT) == PLAINROOT_UI_RESULT_OK;
}

bool DesignerUi::add_menu_anchor(plainroot_ui_widget* parent, MenuAnchor& anchor,
                                  std::string_view name, std::uint32_t icon) {
  anchor.owner = this;
  anchor.button = icon
      ? plainroot_ui_icon_button_create_v1(context_, icon, name.data(), text_length(name),
                                            0, open_menu, &anchor)
      : plainroot_ui_button_create_v1(context_, name.data(), text_length(name), 0, open_menu, &anchor);
  if (!add_child(parent, anchor.button) ||
      plainroot_ui_widget_set_input_callbacks_v1(anchor.button, menu_input, nullptr, nullptr,
                                                   &anchor) != PLAINROOT_UI_RESULT_OK)
    return false;
  if (icon) {
    if (plainroot_ui_widget_set_tooltip_v1(anchor.button, name.data(), text_length(name)) !=
        PLAINROOT_UI_RESULT_OK)
      return false;
  } else if (plainroot_ui_button_set_style_v1(anchor.button, PLAINROOT_UI_BUTTON_STYLE_TEXT) !=
                 PLAINROOT_UI_RESULT_OK ||
             plainroot_ui_widget_set_style_classes_v1(anchor.button, "app-menu", 8) !=
                 PLAINROOT_UI_RESULT_OK) {
    return false;
  }
  anchor.menu = plainroot_ui_menu_create_v1(context_, anchor.button, 0);
  return anchor.menu && name_widget(anchor.menu, name) &&
      plainroot_ui_menu_set_owner_v1(anchor.menu, anchor.button) == PLAINROOT_UI_RESULT_OK;
}

bool DesignerUi::add_menu_item(MenuAnchor& anchor, Command command, std::string_view name) {
  const auto index = static_cast<std::size_t>(command);
  actions_[index] = {this, command};
  auto* item = plainroot_ui_menu_item_create_v1(
      context_, name.data(), text_length(name), 0, activated, &actions_[index]);
  if (!add_child(anchor.menu, item)) return false;
  buttons_[index] = item;
  return true;
}

void DesignerUi::open_menu(void* data, plainroot_ui_widget*) {
  auto& anchor = *static_cast<MenuAnchor*>(data);
  (void)plainroot_ui_menu_set_open_v1(anchor.menu, 1);
}

bool DesignerUi::menu_open() const {
  for (const auto* anchor : {&file_menu_, &edit_menu_, &help_menu_, &viewport_menu_, &zoom_menu_}) {
    std::uint32_t open = 0;
    if (plainroot_ui_menu_get_open_v1(anchor->menu, &open) == PLAINROOT_UI_RESULT_OK && open)
      return true;
  }
  return false;
}

void DesignerUi::close_viewport_menus() {
  (void)plainroot_ui_menu_set_open_v1(viewport_menu_.menu, 0);
  (void)plainroot_ui_menu_set_open_v1(zoom_menu_.menu, 0);
}

plainroot_ui_result_v1 DesignerUi::menu_input(void* data, plainroot_ui_widget* widget,
    const plainroot_ui_event_v1* event, std::uint8_t* handled) {
  auto& anchor = *static_cast<MenuAnchor*>(data);
  if (event->type == PLAINROOT_UI_EVENT_KEY_DOWN && event->key == PLAINROOT_UI_KEY_DOWN) {
    open_menu(data, widget);
    *handled = PLAINROOT_UI_EVENT_HANDLED;
  } else if (event->type == PLAINROOT_UI_EVENT_POINTER_DOWN) {
    anchor.dismissing = false;
    auto& self = *anchor.owner;
    for (auto* current : {&self.file_menu_, &self.edit_menu_, &self.help_menu_,
                          &self.viewport_menu_, &self.zoom_menu_}) {
      std::uint32_t open = 0;
      if (plainroot_ui_menu_get_open_v1(current->menu, &open) != PLAINROOT_UI_RESULT_OK || !open)
        continue;
      // Close a different popup before normal button activation. A press on
      // the current anchor dismisses its popup and consumes the release.
      (void)plainroot_ui_menu_set_open_v1(current->menu, 0);
      if (current == &anchor) {
        anchor.dismissing = true;
        *handled = PLAINROOT_UI_EVENT_HANDLED;
      }
      break;
    }
  } else if (event->type == PLAINROOT_UI_EVENT_POINTER_UP && anchor.dismissing) {
    anchor.dismissing = false;
    *handled = PLAINROOT_UI_EVENT_HANDLED;
  }
  return PLAINROOT_UI_RESULT_OK;
}

void DesignerUi::update_menu_state() {
  const auto enable = [this](Command command, bool enabled) {
    (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(command)], enabled);
  };
  enable(Command::save, document_open_);
  enable(Command::save_as, document_open_);
  enable(Command::show_recovery, recovery_store_.has_value());
  enable(Command::close_document, document_open_);
  enable(Command::export_application, project_.has_value());
  enable(Command::show_import_report, imported_.has_value());
  enable(Command::review_proposal, agent_enabled_ && proposals_.next_pending());
  const bool can_undo = project_ ? !project_->undo.empty() : history_.can_undo();
  const bool can_redo = project_ ? !project_->redo.empty() : history_.can_redo();
  enable(Command::undo, can_undo);
  enable(Command::redo, can_redo);
  (void)plainroot_ui_widget_set_enabled_v1(undo_action_, can_undo);
  (void)plainroot_ui_widget_set_enabled_v1(redo_action_, can_redo);
  const bool can_edit = document_open_ && selected_node();
  enable(Command::duplicate_widget, can_edit);
  enable(Command::wrap_widget, can_edit);
  enable(Command::move_widget, can_edit);
  (void)plainroot_ui_widget_set_enabled_v1(edit_menu_.button, can_undo || can_redo || can_edit);
}

plainroot_toolkit_result_v1 DesignerUi::register_shortcuts() {
  constexpr auto control = PLAINROOT_TOOLKIT_SHORTCUT_CONTROL;
  constexpr auto shift = PLAINROOT_TOOLKIT_SHORTCUT_SHIFT;
  const auto callback = [](void* data, plainroot_toolkit_application*, plainroot_toolkit_window*,
                           const char*) {
    auto& action = *static_cast<Action*>(data);
    std::uint8_t modal = 0;
    (void)plainroot_ui_context_has_modal_v1(action.self->context_, &modal);
    if (modal || action.self->chooser_ != Chooser::none) return;
    action.self->run(action.command);
  };
  const auto shortcut = [&](Command command, const char* id, const char* label,
                             std::uint32_t key, std::uint32_t modifiers) {
    return plainroot_toolkit_shortcut_v1{sizeof(plainroot_toolkit_shortcut_v1), id, label, key,
        modifiers, 0, callback, &actions_[static_cast<std::size_t>(command)]};
  };
  const plainroot_toolkit_shortcut_v1 shortcuts[]{
      shortcut(Command::new_document, "new", _("New"), 'n', control),
      shortcut(Command::open, "open", _("Open…"), 'o', control),
      shortcut(Command::save, "save", _("Save"), 's', control),
      shortcut(Command::save_as, "save-as", _("Save As…"), 's', control | shift),
      shortcut(Command::close_document, "close", _("Close"), 'w', control),
      shortcut(Command::exit, "exit", _("Exit"), 'q', control),
      shortcut(Command::undo, "undo", _("Undo"), 'z', control),
      shortcut(Command::redo, "redo", _("Redo"), 'z', control | shift),
      shortcut(Command::duplicate_widget, "duplicate-widget", _("Duplicate widget"), 'd', control),
      shortcut(Command::wrap_widget, "wrap-widget", _("Wrap in column"), 'g', control | shift),
  };
  return plainroot_toolkit_window_set_shortcuts_v1(window_, shortcuts, std::size(shortcuts));
}

void DesignerUi::show_about() {
  if (!window_) return;
  plainroot_toolkit_about_dialog_options_v1 options{};
  options.struct_size = sizeof(options);
  options.text_direction = text_direction_;
  options.title_utf8 = _("About");
  options.title_length = text_length(options.title_utf8);
  options.version_label_utf8 = _("Version");
  options.version_label_length = text_length(options.version_label_utf8);
  options.credits_heading_utf8 = _("Credits");
  options.credits_heading_length = text_length(options.credits_heading_utf8);
  options.close_action_utf8 = _("Close");
  options.close_action_length = text_length(options.close_action_utf8);
  if (plainroot_toolkit_window_show_about_dialog_v1(window_, &options) != PLAINROOT_TOOLKIT_RESULT_OK)
    status(_("Could not show the About dialog."));
}

}  // namespace plainroot::designer
