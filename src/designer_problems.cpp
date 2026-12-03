#include "designer_ui.hpp"

#include "builtin_widgets.hpp"
#include "designer_ui_helpers.hpp"

#include <plainroot/ui/accessibility.h>
#include <plainroot/ui/content.h>

#include <utility>

namespace plainroot::designer {
namespace {

std::string accessible_name(const plainroot_ui_widget* widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(widget, &info) != PLAINROOT_UI_RESULT_OK || !info.name_utf8)
    return {};
  return std::string(info.name_utf8, info.name_length);
}

void focus_field(plainroot_ui_widget* group) {
  std::size_t count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(group, &count) != PLAINROOT_UI_RESULT_OK) return;
  for (std::size_t index = 0; index < count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(group, index, &child) == PLAINROOT_UI_RESULT_OK &&
        plainroot_ui_widget_accessibility_perform_action_v1(const_cast<plainroot_ui_widget*>(child),
            PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) == PLAINROOT_UI_RESULT_OK) return;
  }
}

}  // namespace

void DesignerUi::set_field_error(const Property& field, std::string_view message) {
  (void)plainroot_ui_form_field_set_error_v1(field.group, message.data(), text_length(message));
  if (message.empty()) field_problems_.erase(field.group);
  else if (sheet_ == Sheet::properties || sheet_ == Sheet::application || sheet_ == Sheet::instance)
    field_problems_.insert_or_assign(field.group, FieldProblem{sheet_, std::string(message)});
}

void DesignerUi::clear_field_errors(Sheet sheet) {
  if (draft_problem_ && draft_problem_->sheet == sheet) draft_problem_.reset();
  std::erase_if(field_problems_, [&](const auto& entry) {
    if (entry.second.sheet != sheet) return false;
    (void)plainroot_ui_form_field_set_error_v1(entry.first, "", 0);
    return true;
  });
}

void DesignerUi::show_draft_problem(std::string_view message) {
  if (const auto* node = selected_node(); sheet_ == Sheet::properties && node) {
    draft_problem_ = Problem{Problem::Destination::field, node->label, std::string(message),
        nullptr, sheet_, node->id};
  } else if (sheet_ == Sheet::application) {
    draft_problem_ = Problem{Problem::Destination::field, _("Application settings"), std::string(message),
        nullptr, sheet_};
  } else if (sheet_ == Sheet::instance) {
    draft_problem_ = Problem{Problem::Destination::field, _("Instance overrides"), std::string(message),
        nullptr, sheet_, selection_};
  }
  status(message);
}

void DesignerUi::refresh_preview_problems(const Document& rendered) {
  preview_problems_.clear();
#ifndef DESIGNER_WITH_MARKDOWN
  const auto& dependency = builtin_widget(SlotPreview::empty, Kind::markdown);
  const std::string message = std::string(_("Markdown preview is unavailable.")) + ' ' +
      std::string(dependency.package);
  for (const auto& node : rendered.nodes) {
    if (node.kind != Kind::markdown) continue;
    const auto owner = code_outline_nodes_.find(node.id);
    if (owner == code_outline_nodes_.end()) continue;
    const bool editable = owner->second == node.id;
    preview_problems_.push_back({editable ? Problem::Destination::field : Problem::Destination::widget,
        node.label, message, editable ? markdown_.group : nullptr, Sheet::properties, owner->second});
  }
#else
  (void)rendered;
#endif
}

void DesignerUi::show_export_problem(std::string_view message, Problem::Destination destination) {
  const char* title = destination == Problem::Destination::application_export ? _("Application export")
      : destination == Problem::Destination::import_export ? _("Import report") : _("Code export");
  export_problem_ = Problem{destination, title, std::string(message)};
  status(message);
  if (sheet_ == Sheet::problems) show_sheet(Sheet::problems);
}

void DesignerUi::clear_document_problems() {
  clear_field_errors(Sheet::properties);
  clear_field_errors(Sheet::application);
  clear_field_errors(Sheet::instance);
  export_problem_.reset();
}

bool DesignerUi::refresh_problems() {
  std::vector<Problem> problems;
  for (const auto& [field, issue] : field_problems_) {
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    if (plainroot_ui_widget_accessibility_v1(field, &info) != PLAINROOT_UI_RESULT_OK ||
        !(info.state & PLAINROOT_UI_WIDGET_STATE_INVALID)) continue;
    problems.push_back({Problem::Destination::field, accessible_name(field), issue.message, field, issue.sheet,
        issue.sheet == Sheet::properties || issue.sheet == Sheet::instance ? selection_ : 0});
  }
  if (draft_problem_) problems.push_back(*draft_problem_);
  if (export_problem_) problems.push_back(*export_problem_);
  problems.insert(problems.end(), preview_problems_.begin(), preview_problems_.end());

  auto* close = buttons_[static_cast<std::size_t>(Command::close_sheet)];
  if (problems.empty()) {
    first_problem_ = close;
    problem_actions_.clear();
    return replace_child(problems_host_, problems_list_, label(context_, _("No problems in this view.")));
  }

  auto list = own_widget(plainroot_ui_list_create_v1(context_, 0));
  std::map<plainroot_ui_widget*, Problem> actions;
  plainroot_ui_widget* first = nullptr;
  for (auto& problem : problems) {
    auto* row = plainroot_ui_list_item_create_v1(context_, 0);
    if (!add_child(list.get(), row)) return false;
    auto* content = plainroot_ui_rich_text_create_v1(context_, 0, 1);
    if (!add_child(row, content)) return false;
    const auto title = problem.title + '\n';
    const auto description = title + problem.message;
    const std::string_view action = _("Go to problem");
    auto* jump = plainroot_ui_icon_button_create_v1(context_, PLAINROOT_UI_ICON_ARROW_FORWARD,
        action.data(), text_length(action), 0, activate_problem, this);
    if (!add_child(row, jump) ||
        plainroot_ui_list_item_set_variant_v1(row, PLAINROOT_UI_LIST_ITEM_TWO_LINE) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_rich_text_append_v1(content, title.data(), text_length(title), PLAINROOT_UI_COLOR_ON_SURFACE_V3,
            PLAINROOT_UI_RICH_TEXT_BOLD, nullptr, 0, nullptr, nullptr) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_rich_text_append_v1(content, problem.message.data(), text_length(problem.message),
            PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0, nullptr, 0, nullptr, nullptr) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_accessible_description_v1(jump, description.data(), text_length(description)) !=
            PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_tooltip_v1(jump, action.data(), text_length(action)) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_input_callbacks_v1(jump, overlay_input, nullptr, nullptr, this) !=
            PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_input_callbacks_v1(content, overlay_input, nullptr, nullptr, this) !=
            PLAINROOT_UI_RESULT_OK) return false;
    if (!first) first = jump;
    actions.emplace(jump, std::move(problem));
  }
  if (!replace_child(problems_host_, problems_list_, list.release())) return false;
  problem_actions_ = std::move(actions);
  first_problem_ = first;
  return true;
}

void DesignerUi::activate_problem(void* data, plainroot_ui_widget* row) {
  auto& self = *static_cast<DesignerUi*>(data);
  const auto problem = self.problem_actions_.find(row);
  if (self.sheet_ == Sheet::problems && problem != self.problem_actions_.end())
    self.show_problem(problem->second);
}

void DesignerUi::show_problem(Problem problem) {
  if (problem.node && problem.node != selection_ && has_property_draft()) {
    confirm_property_discard([this, problem = std::move(problem)] { show_problem(problem); });
    return;
  }
  dismiss_sheet(false);
  if (problem.node && !select_node(problem.node)) return;
  switch (problem.destination) {
    case Problem::Destination::field:
      if (!switch_to_preview()) return;
      show_sheet(problem.sheet);
      focus_field(problem.field);
      break;
    case Problem::Destination::widget:
      reveal_outline();
      break;
    case Problem::Destination::code: {
      if (plainroot_ui_button_group_set_value_v1(view_modes_, static_cast<int>(WorkspaceView::code)) !=
          PLAINROOT_UI_RESULT_OK) return;
      view_selected(this, view_modes_);
      const auto action = code_review_ ? (code_review_->replacement_available ? Command::replace_code
                                                                             : Command::close_code_review)
                                       : Command::export_source;
      (void)plainroot_ui_widget_accessibility_perform_action_v1(buttons_[static_cast<std::size_t>(action)],
          PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
      break;
    }
    case Problem::Destination::application_export:
      run(Command::export_application);
      break;
    case Problem::Destination::import_export:
      show_import_report();
      break;
  }
}

}  // namespace plainroot::designer
