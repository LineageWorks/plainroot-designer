#include "designer_ui.hpp"
#include "designer_ui_helpers.hpp"
#include "rich_text_properties.hpp"

namespace plainroot::designer {

bool DesignerUi::add_rich_text_fields(plainroot_ui_widget* parent) {
  auto section = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0));
  const std::string_view title = _("Text spans");
  const std::string_view span = _("Span to edit");
  auto actions = own_widget(plainroot_ui_toolbar_create_v1(context_, title.data(), text_length(title), 0));
  span_choice_.group = plainroot_ui_form_field_create_v1(context_, span.data(), text_length(span), nullptr, 0, 4, 0);
  if (!add_child(section.get(), span_choice_.group) ||
      !add_child(actions.get(), icon_button(Command::add_span, PLAINROOT_UI_ICON_ADD, _("Add span"))) ||
      !add_child(actions.get(), icon_button(Command::remove_span, PLAINROOT_UI_ICON_DELETE, _("Remove span"))) ||
      !add_child(actions.get(), icon_button(Command::move_span_up, PLAINROOT_UI_ICON_ARROW_UP, _("Move span up"))) ||
      !add_child(actions.get(), icon_button(Command::move_span_down, PLAINROOT_UI_ICON_ARROW_DOWN, _("Move span down"))) ||
      !add_child(section.get(), actions.release()) ||
      !add_property(section.get(), span_text_, _("Span text"), maximum_value_bytes, true) ||
      !add_appearance_field(section.get(), span_style_, _("Span style"),
          std::array<std::string_view, rich_text_styles.size()>{
              _("Plain text"), _("Bold"), _("Italic"), _("Bold italic"),
              _("Underline"), _("Strikethrough"), _("Code")}) ||
      !add_property(section.get(), span_action_, _("Link action ID"), maximum_action_bytes) ||
      plainroot_ui_widget_set_text_direction_v1(span_action_.input, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK)
    return false;
  for (auto* control : {span_text_.input, span_action_.input,
      buttons_[static_cast<std::size_t>(Command::add_span)], buttons_[static_cast<std::size_t>(Command::remove_span)],
      buttons_[static_cast<std::size_t>(Command::move_span_up)], buttons_[static_cast<std::size_t>(Command::move_span_down)]})
    if (plainroot_ui_widget_set_input_callbacks_v1(control, overlay_input, nullptr, nullptr, this) !=
        PLAINROOT_UI_RESULT_OK) return false;
  rich_text_fields_ = section.get();
  return plainroot_ui_widget_set_visible_v1(section.get(), 0) == PLAINROOT_UI_RESULT_OK &&
      add_child(parent, section.release());
}

void DesignerUi::refresh_rich_text_fields(const Node& node) {
  const bool rich_text = node.kind == Kind::rich_text;
  (void)plainroot_ui_widget_set_visible_v1(rich_text_fields_, rich_text);
  if (!rich_text) return;
  span_draft_ = node.spans;
  selected_span_ = 0;
  if (!rebuild_span_choices()) status(_("Could not update the design view."));
}

bool DesignerUi::rebuild_span_choices() {
  const std::string_view title = _("Span to edit");
  auto dropdown = own_widget(plainroot_ui_dropdown_create_v1(
      context_, title.data(), text_length(title), 0, span_selected, this));
  if (!name_widget(dropdown.get(), title) ||
      plainroot_ui_widget_set_input_callbacks_v1(dropdown.get(), overlay_input, nullptr, nullptr, this) !=
          PLAINROOT_UI_RESULT_OK) return false;
  for (std::size_t index = 0; index < span_draft_.size(); ++index) {
    const auto& span = span_draft_[index];
    if (!add_child(dropdown.get(), plainroot_ui_list_box_option_create_v1(
            context_, span.id.data(), text_length(span.id), static_cast<int32_t>(index), 0)))
      return false;
  }
  if (plainroot_ui_dropdown_set_value_v1(dropdown.get(), static_cast<int32_t>(selected_span_)) !=
          PLAINROOT_UI_RESULT_OK ||
      !replace_child(span_choice_.group, span_choice_.input, dropdown.release()))
    return false;
  show_span();
  return true;
}

void DesignerUi::show_span() {
  const auto& span = span_draft_[selected_span_];
  replace_text(span_text_.input, span.text);
  replace_text(span_action_.input, span.action);
  const auto index = rich_text_style(span.style) - rich_text_styles.data();
  (void)plainroot_ui_dropdown_set_value_v1(span_style_.input, static_cast<int32_t>(index));
  (void)plainroot_ui_form_field_set_error_v1(span_text_.group, "", 0);
  (void)plainroot_ui_form_field_set_error_v1(span_action_.group, "", 0);
  for (const auto* field : {&span_text_, &span_action_, &span_style_}) note_clean_property(*field);
  for (const auto& [command, enabled] : {std::pair{Command::add_span, span_draft_.size() < maximum_rich_spans},
      {Command::remove_span, span_draft_.size() > 1}, {Command::move_span_up, selected_span_ != 0},
      {Command::move_span_down, selected_span_ + 1 < span_draft_.size()}})
    (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(command)], enabled);
}

bool DesignerUi::read_span(std::vector<RichSpan>& spans) {
  if (selected_span_ >= spans.size()) return false;
  const auto text = field_text(span_text_.input);
  const auto action = field_text(span_action_.input);
  if (!valid_paragraph_text(text))
    return field_error(span_text_, _("Enter span text using spaces and line breaks."));
  if (!action.empty() && !valid_action_id(action))
    return field_error(span_action_, _("Use lowercase letters, digits, dots, underscores, or hyphens."));
  int32_t style = 0;
  uint32_t present = 0;
  if (plainroot_ui_dropdown_get_value_v1(span_style_.input, &style, &present) != PLAINROOT_UI_RESULT_OK ||
      !present || style < 0 || static_cast<std::size_t>(style) >= rich_text_styles.size()) return false;
  auto& span = spans[selected_span_];
  span.text = text;
  span.action = action;
  span.style = rich_text_styles[static_cast<std::size_t>(style)].token;
  if (!valid_rich_spans(spans)) return field_error(span_text_, _("Use at most 2048 bytes across all spans."));
  return true;
}

void DesignerUi::span_selected(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  int32_t index = 0;
  uint32_t present = 0;
  if (plainroot_ui_dropdown_get_value_v1(widget, &index, &present) != PLAINROOT_UI_RESULT_OK ||
      !present || index < 0 || static_cast<std::size_t>(index) >= self.span_draft_.size()) return;
  auto draft = self.span_draft_;
  if (!self.read_span(draft)) {
    (void)plainroot_ui_dropdown_set_value_v1(widget, static_cast<int32_t>(self.selected_span_));
    return;
  }
  self.span_draft_ = std::move(draft);
  self.selected_span_ = static_cast<std::size_t>(index);
  self.show_span();
}

void DesignerUi::edit_span(Command command) {
  const auto* node = selected_node();
  if (sheet_ != Sheet::properties || !node || node->kind != Kind::rich_text) return;
  auto draft = span_draft_;
  auto index = selected_span_;
  if (index >= draft.size() || (command != Command::remove_span && !read_span(draft))) return;
  using Index = std::vector<RichSpan>::difference_type;
  auto current = draft.begin() + static_cast<Index>(index);
  switch (command) {
    case Command::add_span: {
      if (draft.size() >= maximum_rich_spans) return;
      unsigned serial = 1;
      std::string id;
      do {
        id = "span_" + std::to_string(serial++);
      } while (std::ranges::find(draft, id, &RichSpan::id) != draft.end());
      draft.insert(current + 1, {std::move(id), _("New span")});
      ++index;
      if (!valid_rich_spans(draft)) {
        (void)field_error(span_text_, _("Use at most 2048 bytes across all spans."));
        return;
      }
      break;
    }
    case Command::remove_span:
      if (draft.size() == 1) return;
      draft.erase(current);
      index = std::min(index, draft.size() - 1);
      break;
    case Command::move_span_up:
      if (index == 0) return;
      std::iter_swap(current, current - 1);
      --index;
      break;
    case Command::move_span_down:
      if (index + 1 == draft.size()) return;
      std::iter_swap(current, current + 1);
      ++index;
      break;
    default: return;
  }
  span_draft_ = std::move(draft);
  selected_span_ = index;
  if (!rebuild_span_choices()) {
    status(_("Could not update the design view."));
    return;
  }
  auto* focus = command == Command::add_span ? span_text_.input : span_choice_.input;
  (void)plainroot_ui_widget_accessibility_perform_action_v1(focus, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

}  // namespace plainroot::designer
