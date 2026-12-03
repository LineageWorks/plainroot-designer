#include "designer_ui.hpp"

#include "design_files.hpp"
#include "designer_ui_helpers.hpp"
#include "source_export.hpp"

#include <plainroot/source/source.h>
#include <plainroot/ui/content.h>
#include <plainroot/ui/style.h>
#include <glib.h>

#include <algorithm>
#include <cstdio>
#include <new>
#include <ranges>
#include <utility>

namespace plainroot::designer {
namespace {

std::uint32_t syntax_color(std::uint32_t role) {
  switch (role) {
    case PLAINROOT_SOURCE_COMMENT: return PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3;
    case PLAINROOT_SOURCE_KEYWORD:
    case PLAINROOT_SOURCE_DIRECTIVE: return PLAINROOT_UI_COLOR_PRIMARY_V3;
    case PLAINROOT_SOURCE_TYPE:
    case PLAINROOT_SOURCE_PROPERTY: return PLAINROOT_UI_COLOR_TERTIARY_V3;
    case PLAINROOT_SOURCE_STRING:
    case PLAINROOT_SOURCE_LITERAL: return PLAINROOT_UI_COLOR_SECONDARY_V3;
    default: return PLAINROOT_UI_COLOR_ON_SURFACE_V3;
  }
}

struct SourceSpans {
  static constexpr std::size_t max_runs = 8192;
  std::string_view source;
  std::vector<plainroot_ui_rich_text_span_v1> runs;
  std::size_t offset = 0;

  bool append(std::size_t end, std::uint32_t color) {
    if (end == offset) return true;
    const auto length = static_cast<std::uint32_t>(end - offset);
    if (!runs.empty() && runs.back().color_role == color) {
      runs.back().utf8_length += length;
    } else {
      if (runs.size() == max_runs) return false;
      plainroot_ui_rich_text_span_v1 span{};
      span.struct_size = sizeof(span);
      span.utf8 = source.data() + offset;
      span.utf8_length = length;
      span.color_role = color;
      span.decorations = PLAINROOT_UI_RICH_TEXT_CODE;
      runs.push_back(span);
    }
    offset = end;
    return true;
  }
};

WidgetOwner make_source_block(plainroot_ui_context* context, std::string_view source,
                              plainroot_source_language_v1 language) {
  SourceSpans styled{source, {}};
  const auto result = plainroot_source_highlight_v1(language, source.data(), source.size(),
      [](const plainroot_source_token_v1* token, void* data) -> int {
        auto& spans = *static_cast<SourceSpans*>(data);
        try {
          return spans.append(token->offset, PLAINROOT_UI_COLOR_ON_SURFACE_V3) &&
              spans.append(token->offset + token->length, syntax_color(token->role));
        } catch (const std::bad_alloc&) {
          return 0;
        }
      }, &styled);
  try {
    if (result == PLAINROOT_SOURCE_OK && !styled.runs.empty() &&
        styled.append(source.size(), PLAINROOT_UI_COLOR_ON_SURFACE_V3)) {
      auto block = own_widget(plainroot_ui_code_block_create_v1(context, "", 0, 260.0F, 6, 1.0F));
      plainroot_ui_widget* content = nullptr;
      if (plainroot_ui_code_block_get_text_widget_v1(block.get(), &content) == PLAINROOT_UI_RESULT_OK &&
          plainroot_ui_rich_text_clear_v1(content) == PLAINROOT_UI_RESULT_OK &&
          plainroot_ui_rich_text_append_spans_v1(content, styled.runs.data(), styled.runs.size()) ==
              PLAINROOT_UI_RESULT_OK)
        return block;
    }
  } catch (const std::bad_alloc&) {
    // Preserve the selectable plain-text view if highlighting exhausts its budget.
  }
  return own_widget(plainroot_ui_code_block_create_v1(context, source.data(), text_length(source),
      260.0F, 6, 1.0F));
}

const char* write_status(SourceWriteState state) {
  switch (state) {
    case SourceWriteState::written: return _("Code exported.");
    case SourceWriteState::not_durable: return _("File written. Disk durability could not be confirmed.");
    case SourceWriteState::changed: return _("The file changed during review. Compare it again before replacing it.");
    case SourceWriteState::failed: return _("Could not export code.");
    case SourceWriteState::retained_previous: return _("Designer kept a copy of the previous file beside the export.");
  }
  return "";
}

}  // namespace

bool DesignerUi::refresh_source() {
  close_code_review(false);
  const auto& source = show_lua_ ? sources_.lua : sources_.cpp;
  auto code = make_source_block(context_, source, show_lua_ ? PLAINROOT_SOURCE_LUA : PLAINROOT_SOURCE_CPP);
  plainroot_ui_widget* text = nullptr;
  if (!name_widget(code.get(), _("Generated code")) ||
      plainroot_ui_code_block_get_text_widget_v1(code.get(), &text) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_input_callbacks_v1(text, overlay_input, nullptr, nullptr, this) !=
          PLAINROOT_UI_RESULT_OK ||
      !replace_child(code_host_, code_, code.release())) return false;
  const auto& ranges = code_ranges();
  (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(Command::reveal_code_widget)],
                                           !ranges.empty());
  (void)show_selected_code_range();
  return true;
}

bool DesignerUi::build_code_page(plainroot_ui_widget* page) {
  const std::string_view actions_name = _("Generated code actions");
  auto* actions = plainroot_ui_toolbar_create_v1(context_, actions_name.data(), text_length(actions_name), 0);
  source_panel_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 4, 1);
  code_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  auto* copy = button(Command::copy_code, _("Copy code"), PLAINROOT_UI_BUTTON_STYLE_FLAT);
  if (!add_child(page, source_panel_) || !add_child(source_panel_, actions) ||
      !add_child(actions, button(Command::reveal_code_widget, _("Reveal widget in Blueprint"),
                                 PLAINROOT_UI_BUTTON_STYLE_FLAT)) ||
      !add_child(actions, copy) || plainroot_ui_widget_set_enabled_v1(copy, 0) != PLAINROOT_UI_RESULT_OK ||
      !add_child(actions, button(Command::compare_code, _("Compare with file…"), PLAINROOT_UI_BUTTON_STYLE_FLAT)) ||
      !add_child(source_panel_, code_host_)) return false;

  code_review_panel_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 4, 1);
  code_review_path_ = heading(context_, "");
  code_review_note_ = label(context_, "");
  code_review_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  const std::string_view review_name = _("Code comparison");
  auto* controls = plainroot_ui_toolbar_create_v1(context_, review_name.data(), text_length(review_name), 0);
  auto* back = button(Command::close_code_review, _("Back to code"), PLAINROOT_UI_BUTTON_STYLE_TEXT);
  auto* replace = button(Command::replace_code, _("Replace file"), PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL);
  return add_child(page, code_review_panel_) && name_widget(code_review_panel_, review_name) &&
      add_child(code_review_panel_, controls) && add_child(controls, back) && add_child(controls, replace) &&
      add_child(code_review_panel_, code_review_path_) &&
      plainroot_ui_label_set_overflow_tooltip_v1(code_review_path_, 1) == PLAINROOT_UI_RESULT_OK &&
      add_child(code_review_panel_, code_review_note_) && add_child(code_review_panel_, code_review_host_) &&
      plainroot_ui_widget_set_input_callbacks_v1(back, code_review_input, nullptr, nullptr, this) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_input_callbacks_v1(replace, code_review_input, nullptr, nullptr, this) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_visible_v1(code_review_panel_, 0) == PLAINROOT_UI_RESULT_OK;
}

void DesignerUi::copy_generated_code() {
  if (!application_) return;
  const auto& source = show_lua_ ? sources_.lua : sources_.cpp;
  const auto close = [](FILE* file) { (void)fclose(file); };
  const std::unique_ptr<FILE, decltype(close)> file(std::tmpfile(), close);
  const bool copied = file && std::fwrite(source.data(), 1, source.size(), file.get()) == source.size() &&
      std::fflush(file.get()) == 0 &&
      plainroot_toolkit_application_set_clipboard_file_v1(application_, fileno(file.get()), source.size(),
          nullptr, 0) == PLAINROOT_TOOLKIT_RESULT_OK;
  status(copied ? _("Generated code copied.") : _("Could not copy generated code."));
}

void DesignerUi::export_to(std::string_view path, Chooser target) {
  const bool lua = target == Chooser::lua || target == Chooser::compare_lua;
  const bool for_export = target == Chooser::cpp || target == Chooser::lua;
  if (!document_open_ || lua != show_lua_) return show_export_problem(_("Choose the file again for the current code."));
  if (for_export && same_file(path_, path)) return show_export_problem(_("Choose a different file for generated code."));
  const auto& code = lua ? sources_.lua : sources_.cpp;
  auto disk = read_source_export(path);
  if (for_export && disk.state == SourceFileState::missing) {
    const auto result = write_source_export(path, code);
    if (result.state != SourceWriteState::changed) {
      if (result.state == SourceWriteState::written || result.state == SourceWriteState::not_durable)
        close_code_review(false);
      if (result.state != SourceWriteState::written) return show_export_problem(write_status(result.state));
      export_problem_.reset();
      return status(write_status(result.state));
    }
    disk = read_source_export(path);
  }
  if (disk.state != SourceFileState::readable)
    return show_export_problem(_("Choose a readable UTF-8 source file or a new export path."));
  show_code_review(path, std::move(disk.bytes), for_export);
}

void DesignerUi::show_code_review(std::string_view path, std::string disk, bool for_export) {
  const auto& source = show_lua_ ? sources_.lua : sources_.cpp;
  if (disk == source) {
    close_code_review();
    if (for_export) export_problem_.reset();
    return status(_("The file already matches the generated code."));
  }
  const auto difference = compare_source(disk, source, _("No newline at end of file"));
  const auto path_copy = std::string(path);
  const std::unique_ptr<gchar, decltype(&g_free)> name(g_filename_display_name(path_copy.c_str()), g_free);
  const std::string_view comparison_name = _("Source differences");
  auto block = own_widget(plainroot_ui_code_block_create_v1(context_, difference.text.data(),
      text_length(difference.text), 240, 6, 1));
  plainroot_ui_widget* text = nullptr;
  if (!name_widget(block.get(), comparison_name) ||
      plainroot_ui_code_block_get_text_widget_v1(block.get(), &text) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_input_callbacks_v1(text, code_review_input, nullptr, nullptr, this) !=
          PLAINROOT_UI_RESULT_OK ||
      !replace_child(code_review_host_, code_review_block_, block.release()))
    return show_export_problem(_("Could not show the code comparison."));
  const bool replacement_available = for_export && difference.complete;
  code_review_ = CodeReview{path_copy, std::move(disk), replacement_available};
  replace_text(code_review_path_, name.get());
  replace_text(code_review_note_, difference.complete ? _("− File on disk · + Generated code")
      : _("Only part of the comparison fits. Export to a new file to keep both versions."));
  (void)plainroot_ui_widget_set_visible_v1(buttons_[static_cast<std::size_t>(Command::replace_code)],
                                           replacement_available);
  (void)plainroot_ui_widget_set_visible_v1(source_panel_, 0);
  (void)plainroot_ui_widget_set_visible_v1(code_review_panel_, 1);
  if (plainroot_ui_button_group_set_value_v1(view_modes_, static_cast<int>(WorkspaceView::code)) ==
      PLAINROOT_UI_RESULT_OK) view_selected(this, view_modes_);
  (void)plainroot_ui_widget_accessibility_perform_action_v1(text, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  if (for_export)
    show_export_problem(difference.complete ? _("Review the existing file before replacing it.")
        : _("Only part of the comparison fits. Export to a new file to keep both versions."));
  else
    status(_("Code comparison ready."));
}

void DesignerUi::close_code_review(bool restore_focus) {
  if (!code_review_) return;
  code_review_.reset();
  if (code_review_block_) {
    (void)plainroot_ui_widget_destroy_subtree_v1(code_review_block_);
    code_review_block_ = nullptr;
  }
  (void)plainroot_ui_widget_set_visible_v1(code_review_panel_, 0);
  (void)plainroot_ui_widget_set_visible_v1(source_panel_, 1);
  if (restore_focus)
    (void)plainroot_ui_widget_accessibility_perform_action_v1(
        buttons_[static_cast<std::size_t>(Command::compare_code)], PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

void DesignerUi::replace_reviewed_code() {
  if (!code_review_ || !code_review_->replacement_available) return;
  if (same_file(path_, code_review_->path)) return show_export_problem(_("Choose a different file for generated code."));
  const auto& source = show_lua_ ? sources_.lua : sources_.cpp;
  const auto result = write_source_export(code_review_->path, source, code_review_->disk);
  if (result.state == SourceWriteState::changed) {
    auto disk = read_source_export(code_review_->path);
    if (disk.state == SourceFileState::readable)
      show_code_review(code_review_->path, std::move(disk.bytes), true);
    else
      close_code_review();
  } else if (result.state != SourceWriteState::failed) {
    close_code_review();
  }
  if (!result.previous_file.empty()) {
    const std::unique_ptr<gchar, decltype(&g_free)> path(
        g_filename_display_name(result.previous_file.c_str()), g_free);
    const std::unique_ptr<gchar, decltype(&g_free)> message(
        g_strdup_printf(_("Designer kept the previous file at %s."), path.get()), g_free);
    return show_export_problem(message.get());
  }
  if (result.state != SourceWriteState::written) return show_export_problem(write_status(result.state));
  export_problem_.reset();
  status(write_status(result.state));
}

plainroot_ui_result_v1 DesignerUi::code_review_input(void* data, plainroot_ui_widget*,
    const plainroot_ui_event_v1* event, std::uint8_t* handled) {
  auto& self = *static_cast<DesignerUi*>(data);
  if (event->type == PLAINROOT_UI_EVENT_KEY_DOWN && event->key == PLAINROOT_UI_KEY_ESCAPE &&
      self.code_review_ && !self.menu_open()) {
    self.close_code_review();
    *handled = PLAINROOT_UI_EVENT_HANDLED;
  }
  return PLAINROOT_UI_RESULT_OK;
}

}  // namespace plainroot::designer
