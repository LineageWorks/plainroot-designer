#include "designer_ui.hpp"

#include "design_files.hpp"
#include "designer_ui_helpers.hpp"
#include "lua_import.hpp"

#include <plainroot/ui/content.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <set>
#include <utility>

namespace plainroot::designer {
namespace {

std::string_view recovery_text(Recovery recovery) {
  switch (recovery) {
    case Recovery::complete: return _("Recovered");
    case Recovery::partial: return _("Needs review");
    case Recovery::opaque: return _("Placeholder");
  }
  return {};
}

std::string issue_text(const ImportIssue& issue) {
  const char* message = nullptr;
  switch (issue.kind) {
    case ImportIssueKind::unsupported_view_field: message = _("View field %s was skipped."); break;
    case ImportIssueKind::unmapped_text_metadata: message = _("Text metadata %s was skipped."); break;
    case ImportIssueKind::invalid_properties: return _("This widget has unsupported property values.");
    case ImportIssueKind::unsupported_widget: return _("This widget type is outside the import subset.");
    case ImportIssueKind::reduced_limit: message = _("Designer uses a lower limit for %s."); break;
    case ImportIssueKind::slot_flex: return _("The slot uses Designer’s default flex.");
    case ImportIssueKind::unsupported_property: message = _("Widget property %s was skipped."); break;
    case ImportIssueKind::unresolved_cpp: return _("Designer could not resolve this C++ reference.");
    case ImportIssueKind::dynamic_cpp: return _("This C++ branch or loop needs manual recovery.");
    case ImportIssueKind::host_callback: return _("The application host must supply this behavior.");
  }
  if (!message) return {};
  const auto* field = issue.field.empty() ? "?" : issue.field.c_str();
  std::array<char, maximum_label_bytes + 256> text{};
  std::snprintf(text.data(), text.size(), message, field);
  return text.data();
}

bool continuation(char value) { return (static_cast<unsigned char>(value) & 0xc0) == 0x80; }

std::pair<std::size_t, std::size_t> line_and_column(std::string_view prefix) {
  std::size_t line = 1;
  std::size_t column = 1;
  for (std::size_t offset = 0; offset < prefix.size(); ++offset) {
    const auto byte = prefix[offset];
    if (byte == '\n' || (byte == '\r' && (offset + 1 == prefix.size() || prefix[offset + 1] != '\n'))) {
      ++line;
      column = 1;
    } else if (byte != '\r' && !continuation(byte)) {
      ++column;
    }
  }
  return {line, column};
}

std::string source_location(std::string_view prefix) {
  const auto [line, column] = line_and_column(prefix);
  std::array<char, 128> location{};
  std::snprintf(location.data(), location.size(), _("Line %zu, column %zu"), line, column);
  return location.data();
}

std::string format_excerpt(std::string_view bytes) {
  std::string text;
  text.reserve(bytes.size());
  for (std::size_t offset = 0; offset < bytes.size(); ++offset) {
    const auto byte = static_cast<unsigned char>(bytes[offset]);
    if (byte == '\t') {
      text.append(4, ' ');
    } else if (byte == '\r') {
      if (offset + 1 == bytes.size() || bytes[offset + 1] != '\n') text += '\n';
    } else if (byte == '\n' || (byte >= 0x20 && byte != 0x7f)) {
      text += bytes[offset];
    } else {
      text += '?';
    }
  }
  return text;
}

}  // namespace

bool DesignerUi::import_source(const std::string& project, const std::string& relative_view,
                               ImportLanguage language) {
  if (cpp_import_selection_) return false;
  const bool cpp = language == ImportLanguage::cpp;
  const bool accepted_path = cpp ? is_cpp_view_path(relative_view) : relative_view.ends_with(".ui.lua");
  auto source = accepted_path
      ? read_project_view(project.c_str(), relative_view.c_str()) : std::nullopt;
  if (!source) {
    status(cpp ? _("Choose a readable C++ view inside the selected project.") :
        _("Choose a readable .ui.lua view inside the selected project."));
    return false;
  }
  if (cpp) {
    auto result = find_cpp_views(*source, relative_view);
    if (result.views.empty()) {
      status(cpp_import_error(result.error));
      return false;
    }
    if (result.views.size() > 1)
      return show_cpp_import_choices(std::move(result.views), std::move(*source));
    return apply_import(std::move(result.views.front().view), std::move(*source), language);
  }
  auto imported = import_lua_view(*source, relative_view);
  if (!imported) {
    status(_("The file does not contain a supported literal Lua view."));
    return false;
  }
  return apply_import(std::move(*imported), std::move(*source), language);
}

bool DesignerUi::show_cpp_import_choices(std::vector<CppViewCandidate> views, std::string source) {
  if (!window_) {
    status(cpp_import_error(CppImportError::ambiguous_view));
    return false;
  }
  const auto unavailable = [this] {
    status(_("Could not show the C++ view chooser."));
    return false;
  };
  const std::string_view title = _("Choose a C++ view");
  auto panel = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 1));
  auto* padding = plainroot_ui_padding_create_v1(context_, 16, 16, 16, 16, 1);
  auto* column = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  auto* path = label(context_, views.front().view.report.path);
  auto* scroll = plainroot_ui_vertical_scroll_area_create_v1(context_, 300, 192, 1);
  auto* scroll_content = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  auto* list = plainroot_ui_list_box_create_v1(context_, 0, 0, nullptr, nullptr);
  if (!name_widget(panel.get(), title) || !add_child(panel.get(), padding) || !add_child(padding, column) ||
      !add_child(column, heading(context_, title)) || !add_child(column, path) ||
      plainroot_ui_widget_set_text_direction_v1(path, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_label_set_overflow_tooltip_v1(path, 1) != PLAINROOT_UI_RESULT_OK ||
      !add_child(column, scroll) || !add_child(scroll, scroll_content) || !add_child(scroll_content, list) ||
      !name_widget(list, _("C++ views"))) return unavailable();

  plainroot_ui_widget* first_option = nullptr;
  for (std::size_t index = 0; index < views.size(); ++index) {
    const auto& view = views[index];
    std::string name = valid_label(view.function) ? view.function : _("Unnamed C++ view");
    if (text_direction_ == PLAINROOT_UI_TEXT_RTL) name = "\u2068" + name + "\u2069";
    const auto caption = name + " · " + source_location(std::string_view(source).substr(0, view.offset));
    auto* option = plainroot_ui_list_box_option_create_v1(context_, caption.data(), text_length(caption),
        static_cast<std::int32_t>(index + 1), 0);
    if (!add_child(list, option) || plainroot_ui_widget_set_tooltip_v1(option, caption.data(), text_length(caption)) !=
        PLAINROOT_UI_RESULT_OK) return unavailable();
    if (index == 0) first_option = option;
  }
  auto* actions = plainroot_ui_wrap_create_v1(context_, 8, 4, 0);
  if (plainroot_ui_list_box_set_value_v1(list, 1) != PLAINROOT_UI_RESULT_OK || !add_child(column, actions) ||
      !add_child(actions, button(Command::select_cpp_view, _("Import view"), PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL)) ||
      !add_child(actions, button(Command::cancel_cpp_selection, _("Cancel"), PLAINROOT_UI_BUTTON_STYLE_TEXT)))
    return unavailable();

  const plainroot_toolkit_sheet_options_v1 options{sizeof(options), 1, 1, 440, 0, cpp_import_choices_closed, this};
  const auto show = work_width_ == WorkWidth::compact ? plainroot_toolkit_window_show_bottom_sheet_v1
                                                       : plainroot_toolkit_window_show_side_sheet_v1;
  if (show(window_, panel.get(), &options) != PLAINROOT_TOOLKIT_RESULT_OK) return unavailable();
  cpp_import_selection_.emplace(CppImportSelection{std::move(views), std::move(source), panel.release(), list, {}});
  (void)plainroot_ui_widget_accessibility_perform_action_v1(first_option, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  return true;
}

void DesignerUi::finish_cpp_import_choice(bool import) {
  if (!cpp_import_selection_) return;
  if (import) {
    std::int32_t value = 0;
    std::uint32_t present = 0;
    if (plainroot_ui_list_box_get_value_v1(cpp_import_selection_->list, &value, &present) != PLAINROOT_UI_RESULT_OK ||
        !present || value < 1 || static_cast<std::size_t>(value) > cpp_import_selection_->views.size()) return;
    cpp_import_selection_->selected = static_cast<std::size_t>(value - 1);
  } else cpp_import_selection_->selected.reset();
  if (plainroot_toolkit_window_dismiss_sheet_v1(window_) != PLAINROOT_TOOLKIT_RESULT_OK && cpp_import_selection_)
    cpp_import_selection_->selected.reset();
}

void DesignerUi::cpp_import_choices_closed(void* data, plainroot_toolkit_window*,
                                           plainroot_toolkit_sheet_dismiss_reason_v1 reason) {
  auto& self = *static_cast<DesignerUi*>(data);
  auto choice = std::exchange(self.cpp_import_selection_, std::nullopt);
  if (!choice) return;
  (void)plainroot_ui_widget_destroy_subtree_v1(choice->panel);
  if (reason == PLAINROOT_TOOLKIT_SHEET_DISMISS_PROGRAMMATIC && choice->selected) {
    auto& candidate = choice->views[*choice->selected];
    (void)self.apply_import(std::move(candidate.view), std::move(choice->source), ImportLanguage::cpp);
  }
}

bool DesignerUi::apply_import(ImportedView imported, std::string source, ImportLanguage language) {
  forget_recovery();
  clear_document_problems();
  dismiss_sheet(false);
  property_widget_ = 0;
  project_.reset();
  document_open_ = true;
  saved_document_ = {};
  saved_bytes_.clear();
  path_.clear();
  action_selection_ = 0;
  outline_collapsed_.clear();
  const auto& nodes = imported.report.nodes;
  auto first = std::ranges::find(nodes, Recovery::opaque, &ImportedNode::recovery);
  if (first == nodes.end()) first = std::ranges::find(nodes, Recovery::partial, &ImportedNode::recovery);
  const auto result = first == nodes.end() && imported.report.issues.empty() ? 0 :
      static_cast<std::size_t>(first - nodes.begin());
  selection_ = result < nodes.size() ? nodes[result].id : imported.design.nodes.front().id;
  reset_image_previews();
  history_.reset(std::move(imported.design));
  sync_agent_document(true);
  imported_ = ImportSession{std::move(imported.report), std::move(source), result, false};
  if (!refresh()) {
    status(_("Could not update the design view."));
    return false;
  }
  status(language == ImportLanguage::cpp ? _("C++ view imported into a new design.") : _("Lua view imported into a new design."));
  show_import_report();
  return true;
}

bool DesignerUi::build_import_report(plainroot_ui_widget* parent) {
  import_panel_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0);
  import_details_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0);
  import_source_panel_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0);
  import_identity_ = heading(context_, {});
  import_reasons_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  import_source_path_ = label(context_, {});
  import_source_title_ = heading(context_, {});
  import_source_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  import_excerpt_limit_ = label(context_, _("Source range shortened."));
  auto* navigation = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, 4, 0);
  auto* result_slot = plainroot_ui_alignment_create_v1(
      context_, PLAINROOT_UI_ALIGN_CENTER, PLAINROOT_UI_ALIGN_CENTER, 1);
  auto* previous = icon_button(Command::previous_import_result, PLAINROOT_UI_ICON_ARROW_BACK, _("Previous result"));
  auto* next = icon_button(Command::next_import_result, PLAINROOT_UI_ICON_ARROW_FORWARD, _("Next result"));
  auto* source = button(Command::view_import_source, _("View source"), PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL);
  auto* back = button(Command::back_to_import_report, _("Back to import report"));
  auto* save = button(Command::save_import_copy, _("Export import copy…"));
  auto* code = button(Command::save_import_code, _("Export code with report…"));
  if (!add_child(parent, import_panel_) || !add_child(import_panel_, import_details_) ||
      !add_child(import_details_, navigation) || !add_child(navigation, previous) ||
      !add_child(navigation, result_slot) || !add_child(result_slot, import_identity_) ||
      !add_child(navigation, next) ||
      !add_child(import_details_, import_reasons_host_) || !add_child(import_details_, source) ||
      !add_child(import_details_, save) || !add_child(import_details_, code) ||
      !add_child(import_panel_, import_source_panel_) ||
      !add_child(import_source_panel_, back) || !add_child(import_source_panel_, import_source_title_) ||
      !add_child(import_source_panel_, import_source_path_) ||
      !add_child(import_source_panel_, import_source_host_) ||
      !add_child(import_source_panel_, import_excerpt_limit_) ||
      plainroot_ui_widget_set_text_direction_v1(import_source_path_, PLAINROOT_UI_TEXT_LTR) !=
          PLAINROOT_UI_RESULT_OK) return false;
  for (auto* control : {previous, next, source, back, save, code})
    if (plainroot_ui_widget_set_input_callbacks_v1(control, overlay_input, nullptr, nullptr, this) !=
        PLAINROOT_UI_RESULT_OK) return false;
  return true;
}

void DesignerUi::show_import_report() {
  if (!imported_ || !switch_to_preview()) return;
  imported_->viewing_source = false;
  refresh_import_report();
  show_sheet(Sheet::import_report);
}

void DesignerUi::refresh_import_report() {
  auto& session = *imported_;
  const auto& report = session.report;
  const ImportedNode* node = session.result < report.nodes.size() ? &report.nodes[session.result] : nullptr;
  const auto state = node ? recovery_text(node->recovery) : recovery_text(Recovery::partial);
  const std::string label = node ? node->label : _("View definition");
  const auto& issues = node ? node->issues : report.issues;
  const auto total = report.nodes.size() + (report.issues.empty() ? 0 : 1);
  std::array<char, 128> position{};
  std::snprintf(position.data(), position.size(), _("Result %zu of %zu"), session.result + 1, total);
  replace_text(import_identity_, position.data());
  std::string details = label + '\n' + std::string(state);
  std::set<std::string> shown;
  for (const auto& issue : issues) {
    auto line = issue_text(issue);
    if (!shown.insert(line).second) continue;
    if (details.size() > 4096) {
      details += '\n';
      details += _("See the exported report for additional issues.");
      break;
    }
    details += '\n';
    details += line;
  }
  auto text = own_widget(plainroot_ui_rich_text_create_v1(context_, 260, 0));
  if (text && plainroot_ui_rich_text_append_v1(text.get(), details.data(), text_length(details),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0, nullptr, 0, nullptr, nullptr) == PLAINROOT_UI_RESULT_OK)
    (void)replace_child(import_reasons_host_, import_reasons_, text.release());
  const auto set_enabled = [&](Command control, bool enabled) {
    (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(control)], enabled);
  };
  set_enabled(Command::previous_import_result, session.result > 0);
  set_enabled(Command::next_import_result, session.result + 1 < total);
  (void)plainroot_ui_widget_set_visible_v1(import_details_, !session.viewing_source);
  (void)plainroot_ui_widget_set_visible_v1(import_source_panel_, session.viewing_source);
}

void DesignerUi::follow_import_selection(NodeId id) {
  if (!imported_) return;
  const auto& nodes = imported_->report.nodes;
  const auto entry = std::ranges::find(nodes, id, &ImportedNode::id);
  if (entry == nodes.end()) return;
  const auto result = static_cast<std::size_t>(entry - nodes.begin());
  if (result == imported_->result) return;
  imported_->result = result;
  imported_->viewing_source = false;
  if (sheet_ == Sheet::import_report) refresh_import_report();
}

void DesignerUi::step_import_result(bool next) {
  if (!imported_ || finish_property_edit_first()) return;
  auto& session = *imported_;
  const auto& report = session.report;
  const auto total = report.nodes.size() + (report.issues.empty() ? 0 : 1);
  if (next ? session.result + 1 >= total : session.result == 0) return;
  if (next) ++session.result;
  else --session.result;
  if (session.result < report.nodes.size()) {
    const auto id = report.nodes[session.result].id;
    if (find_node(history_.document(), id)) select_node(id);
  }
  refresh_import_report();
  if (session.result == 0 || session.result + 1 == total)
    (void)plainroot_ui_widget_accessibility_perform_action_v1(
        buttons_[static_cast<std::size_t>(Command::view_import_source)], PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

void DesignerUi::show_import_source(bool visible) {
  if (!imported_ || sheet_ != Sheet::import_report) return;
  auto& session = *imported_;
  if (visible) {
    const auto& report = session.report;
    const auto range = session.result < report.nodes.size() ?
        report.nodes[session.result].range : report.issues.front().range;
    const std::string_view bytes = session.source;
    replace_text(import_source_title_, source_location(bytes.substr(0, range.start)));
    replace_text(import_source_path_, report.path);
    auto end = std::min(range.end, range.start + 4096);
    while (end < range.end && continuation(bytes[end])) --end;
    const auto excerpt = format_excerpt(bytes.substr(range.start, end - range.start));
    auto code = own_widget(plainroot_ui_code_block_create_v1(context_, excerpt.data(),
        text_length(excerpt), 260, 8, 0));
    if (!code || plainroot_ui_widget_set_text_direction_v1(code.get(), PLAINROOT_UI_TEXT_LTR) !=
        PLAINROOT_UI_RESULT_OK || !name_widget(code.get(), _("Source excerpt")) ||
        !replace_child(import_source_host_, import_excerpt_, code.release())) {
      status(_("Could not show the source excerpt."));
      return;
    }
    (void)plainroot_ui_widget_set_visible_v1(import_excerpt_limit_, end != range.end);
  }
  session.viewing_source = visible;
  (void)plainroot_ui_scroll_area_set_offset_v1(sheet_scroll_, 0, 0);
  refresh_import_report();
  const auto action = visible ? Command::back_to_import_report : Command::view_import_source;
  (void)plainroot_ui_widget_accessibility_perform_action_v1(
      buttons_[static_cast<std::size_t>(action)], PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

void DesignerUi::write_import_copy(std::string_view parent, ImportBundleContents contents) {
  if (!imported_) return;
  const bool code = contents == ImportBundleContents::design_and_code;
  const auto bundle = import_bundle({history_.document(), imported_->report}, contents);
  const auto output = std::filesystem::path(parent) / (code ? "imported-code" : "imported-view");
  if (!bundle || !write_application_bundle(output.string(), *bundle)) {
    show_export_problem(_("Could not write the import. Choose a new directory."), Problem::Destination::import_export);
    return;
  }
  export_problem_.reset();
  status(code ? _("Code and report exported to the imported-code folder.")
              : _("Import copy exported to the imported-view folder."));
}

}  // namespace plainroot::designer
