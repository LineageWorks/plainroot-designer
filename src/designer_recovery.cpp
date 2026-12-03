#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace plainroot::designer {
namespace {

std::string draft_label(const RecoveryEntry& entry) {
  std::string name = std::filesystem::path(entry.path).filename().native();
  if (!valid_label(name)) name = _("Untitled design");
  std::tm local{};
  std::array<char, 48> time{};
  if (localtime_r(&entry.modified, &local) && std::strftime(time.data(), time.size(), "%Y-%m-%d %H:%M:%S", &local))
    name += " · " + std::string(time.data());
  return name;
}

}  // namespace

void DesignerUi::enable_recovery(bool offer_on_startup) {
  auto directory = RecoveryStore::default_directory();
  if (directory.empty()) return;
  recovery_store_.emplace(std::move(directory));
  update_menu_state();
  if (offer_on_startup) show_recovery(true);
}

bool DesignerUi::persist_recovery() {
  if (!recovery_store_) return false;
  if (!document_open_ || !dirty()) {
    if (recovery_lease_ && !retain_recovery_) forget_recovery();
    return true;
  }
  const auto contents = encode_current();
  std::error_code error;
  const auto path = path_.empty() ? std::string{} : std::filesystem::absolute(path_, error).native();
  const auto view = project_ ? project_->design.views[project_->current_view].id : std::string{};
  RecoveryDraft draft{path, saved_bytes_, contents.value_or(std::string{}), view, selection_};
  if (last_recovery_ == draft) return true;
  if (contents && !error && !recovery_lease_)
    if (auto lease = recovery_store_->create()) recovery_lease_.emplace(std::move(*lease));
  const bool saved = contents && !error && recovery_lease_ && recovery_lease_->write(draft);
  (void)plainroot_ui_widget_set_visible_v1(recovery_error_, !saved);
  if (saved) last_recovery_ = std::move(draft);
  return saved;
}

void DesignerUi::forget_recovery(bool discard) {
  if (!recovery_lease_) return;
  const bool cleared = (retain_recovery_ && !discard) || recovery_lease_->erase();
  recovery_lease_.reset();
  last_recovery_.reset();
  retain_recovery_ = false;
  (void)plainroot_ui_widget_set_visible_v1(recovery_error_, !cleared);
}

void DesignerUi::show_recovery(bool quiet) {
  if (!recovery_store_ || !window_ || recovery_panel_ || !recovery_choice_.empty()) return;
  auto entries = recovery_store_->list();
  if (entries.empty()) {
    if (!quiet) status(_("No unsaved designs are available to recover."));
    return;
  }
  const std::string_view title = _("Recover unsaved designs");
  auto panel = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 12, 0));
  auto* body = plainroot_ui_padding_create_v1(context_, 16, 16, 16, 16, 1);
  auto* column = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 12, 0);
  auto* scroll = plainroot_ui_vertical_scroll_area_create_v1(context_, 280, 152, 1);
  auto* scroll_content = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  auto* list = plainroot_ui_list_box_create_v1(context_, 0, 0, nullptr, nullptr);
  if (!name_widget(panel.get(), title) || !add_child(panel.get(), body) || !add_child(body, column) ||
      !add_child(column, heading(context_, title)) || !add_child(column, scroll) ||
      !add_child(scroll, scroll_content) || !add_child(scroll_content, list) ||
      !name_widget(list, _("Recovery drafts"))) return status(_("Could not show recovery drafts."));
  for (std::size_t index = 0; index < entries.size(); ++index) {
    const auto caption = draft_label(entries[index]);
    auto* option = plainroot_ui_list_box_option_create_v1(context_, caption.data(), text_length(caption),
        static_cast<std::int32_t>(index + 1), 0);
    if (!add_child(list, option)) return status(_("Could not show recovery drafts."));
    if (valid_label(entries[index].path))
      (void)plainroot_ui_widget_set_tooltip_v1(option, entries[index].path.data(), text_length(entries[index].path));
  }
  if (plainroot_ui_list_box_set_value_v1(list, 1) != PLAINROOT_UI_RESULT_OK)
    return status(_("Could not show recovery drafts."));
  auto* actions = plainroot_ui_wrap_create_v1(context_, 8, 4, 0);
  if (!add_child(column, actions) || !add_child(actions, button(Command::restore_recovery, _("Restore"))) ||
      !add_child(actions, button(Command::discard_recovery, _("Discard draft…"), PLAINROOT_UI_BUTTON_STYLE_TEXT)) ||
      !add_child(actions, button(Command::close_recovery, _("Close"), PLAINROOT_UI_BUTTON_STYLE_TEXT)))
    return status(_("Could not show recovery drafts."));
  const plainroot_toolkit_sheet_options_v1 options{sizeof(options), 1, 1, 440, 0, recovery_closed, this};
  const auto show = work_width_ == WorkWidth::compact ? plainroot_toolkit_window_show_bottom_sheet_v1
                                                       : plainroot_toolkit_window_show_side_sheet_v1;
  if (show(window_, panel.get(), &options) != PLAINROOT_TOOLKIT_RESULT_OK) {
    status(_("Could not show recovery drafts."));
    return;
  }
  recovery_entries_ = std::move(entries);
  recovery_picker_ = list;
  recovery_panel_ = panel.release();
}

void DesignerUi::choose_recovery(Command command) {
  if (!recovery_panel_) return;
  if (command != Command::close_recovery) {
    std::int32_t value = 0;
    std::uint32_t has_value = 0;
    if (plainroot_ui_list_box_get_value_v1(recovery_picker_, &value, &has_value) != PLAINROOT_UI_RESULT_OK ||
        !has_value || value < 1 || static_cast<std::size_t>(value) > recovery_entries_.size()) return;
    recovery_choice_ = recovery_entries_[value - 1].id;
  }
  recovery_action_ = command;
  (void)plainroot_toolkit_window_dismiss_sheet_v1(window_);
}

void DesignerUi::recovery_closed(void* data, plainroot_toolkit_window*, plainroot_toolkit_sheet_dismiss_reason_v1) {
  auto& self = *static_cast<DesignerUi*>(data);
  (void)plainroot_ui_widget_destroy_subtree_v1(std::exchange(self.recovery_panel_, nullptr));
  self.recovery_picker_ = nullptr;
  self.recovery_entries_.clear();
  const auto action = std::exchange(self.recovery_action_, Command::close_recovery);
  if (action == Command::restore_recovery) self.restore_recovery(std::exchange(self.recovery_choice_, {}));
  if (action == Command::discard_recovery) self.confirm_recovery_discard();
}

void DesignerUi::confirm_recovery_discard() {
  const std::string_view title = _("Discard this recovery draft?");
  const std::string_view message = _("The unsaved edits in this draft will be deleted.");
  const std::string_view discard = _("Discard");
  const std::string_view cancel = _("Cancel");
  plainroot_toolkit_dialog_options_v1 options{};
  options.struct_size = sizeof(options);
  options.title_utf8 = title.data();
  options.title_length = text_length(title);
  options.message_utf8 = message.data();
  options.message_length = text_length(message);
  options.primary_action_utf8 = discard.data();
  options.primary_action_length = text_length(discard);
  options.secondary_action_utf8 = cancel.data();
  options.secondary_action_length = text_length(cancel);
  options.text_direction = text_direction_;
  options.dismiss_on_escape = 1;
  options.user_data = this;
  options.primary_action = [](void* data, plainroot_toolkit_window*) {
    auto& self = *static_cast<DesignerUi*>(data);
    const auto lease = self.recovery_store_->claim(self.recovery_choice_);
    self.status(lease && lease->erase() ? _("Recovery draft discarded.") : _("Could not discard the recovery draft."));
  };
  options.dismissed = [](void* data, plainroot_toolkit_window*, plainroot_toolkit_dialog_dismiss_reason_v1) {
    static_cast<DesignerUi*>(data)->recovery_choice_.clear();
  };
  if (plainroot_toolkit_window_show_confirmation_dialog_v1(window_, &options) != PLAINROOT_TOOLKIT_RESULT_OK) {
    recovery_choice_.clear();
    status(_("Could not show recovery drafts."));
  }
}

void DesignerUi::restore_recovery(std::string_view id) {
  if (finish_property_edit_first()) return;
  auto lease = recovery_store_->claim(id);
  auto draft = lease ? lease->read() : std::nullopt;
  auto design = draft ? decode_document(draft->contents) : std::nullopt;
  auto application = draft && !design ? decode_application(draft->contents) : std::nullopt;
  auto saved_design = design && !draft->baseline.empty() ? decode_document(draft->baseline) : std::nullopt;
  auto saved_project = application && !draft->baseline.empty() ? decode_application(draft->baseline) : std::nullopt;
  if (!draft || (!design && !application) || (!draft->baseline.empty() && !saved_design && !saved_project)) {
    status(_("Could not restore the recovery draft."));
    return;
  }
  if (dirty() && !persist_recovery()) {
    status(_("Save the current design before restoring a draft."));
    return;
  }
  // Release the current draft's lock so the user can recover it later.
  recovery_lease_.emplace(std::move(*lease));
  retain_recovery_ = false;
  last_recovery_ = *draft;
  clear_document_problems();
  reset_image_previews();
  dismiss_sheet(false);
  property_widget_ = 0;
  imported_.reset();
  outline_collapsed_.clear();
  document_open_ = true;
  action_selection_ = 0;
  path_ = std::move(draft->path);
  saved_bytes_ = std::move(draft->baseline);
  selection_ = draft->selection;
  if (application) {
    load_project(std::move(*application), false);
    if (saved_project) {
      project_->saved = encode_application(*saved_project).value_or(std::string{});
      project_->undo.push_back({std::move(*saved_project), std::nullopt});
    }
    const auto view = std::ranges::find(project_->design.views, draft->view, &ApplicationView::id);
    if (view != project_->design.views.end()) {
      project_->current_view = view - project_->design.views.begin();
      history_.reset(view->document);
      (void)refresh_project_picker();
    }
  } else {
    project_.reset();
    saved_document_ = saved_design.value_or(Document{});
    history_.reset(saved_document_);
    (void)history_.commit(std::move(*design));
  }
  sync_agent_document(true);
  status(refresh() ? _("Unsaved design restored.") : _("Could not update the design view."));
}

}  // namespace plainroot::designer
