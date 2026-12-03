#include "designer_ui.hpp"

#include "component_appearance.hpp"
#include "builtin_widgets.hpp"
#include "designer_ui_helpers.hpp"

#include <plainroot/ui/motion.h>

#include <algorithm>
#include <charconv>
#include <cstdio>

namespace plainroot::designer {
namespace {

constexpr plainroot_ui_transition_options_v1 sheet_motion{
    sizeof(sheet_motion), PLAINROOT_UI_TRANSITION_SHARED_AXIS,
    PLAINROOT_UI_TRANSITION_AXIS_INLINE, PLAINROOT_UI_TRANSITION_FORWARD, 1,
    PLAINROOT_UI_TRANSITION_EASING_STANDARD, 0};

constexpr std::array numeric_values{
    &NumericProperties::minimum, &NumericProperties::maximum,
    &NumericProperties::step, &NumericProperties::initial};

constexpr std::int32_t type_sizes = 3;

std::int32_t choice(const plainroot_ui_widget* control) {
  std::int32_t value = 0;
  std::uint32_t present = 0;
  return plainroot_ui_dropdown_get_value_v1(control, &value, &present) ==
      PLAINROOT_UI_RESULT_OK && present ? value : -1;
}

}  // namespace

bool DesignerUi::add_appearance_field(plainroot_ui_widget* parent, Property& field,
    std::string_view caption, std::span<const std::string_view> options) {
  auto group = own_widget(plainroot_ui_form_field_create_v1(
      context_, caption.data(), text_length(caption), nullptr, 0, 4, 0));
  auto control = own_widget(plainroot_ui_dropdown_create_v1(
      context_, caption.data(), text_length(caption), 0, appearance_selected, this));
  if (!name_widget(control.get(), caption)) return false;
  for (std::size_t index = 0; index < options.size(); ++index) {
    const auto option = options[index];
    if (!add_child(control.get(), plainroot_ui_list_box_option_create_v1(
            context_, option.data(), text_length(option), static_cast<std::int32_t>(index), 0)))
      return false;
  }
  field = {group.get(), control.get()};
  return plainroot_ui_widget_set_input_callbacks_v1(control.get(), overlay_input, nullptr, nullptr, this) ==
      PLAINROOT_UI_RESULT_OK && add_child(group.get(), control.release()) && add_child(parent, group.release());
}

void DesignerUi::appearance_selected(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  if (widget == self.typography_.input)
    (void)plainroot_ui_widget_set_enabled_v1(self.type_size_.input, choice(widget) > 0);
  if (widget == self.slot_preview_.input)
    (void)plainroot_ui_widget_set_visible_v1(self.slot_sample_.group,
        choice(widget) == static_cast<std::int32_t>(SlotPreview::editor));
}

bool DesignerUi::add_bundled_icon_field(plainroot_ui_widget* parent, Property& field, std::string_view caption) {
  std::array<std::string_view, PLAINROOT_UI_ICON_COUNT> icon_options{};
  icon_options[0] = _("No icon");
  for (std::uint32_t icon = 1; icon < icon_options.size(); ++icon)
    icon_options[icon] = plainroot_ui_icon_name_v1(icon);
  return add_appearance_field(parent, field, caption, icon_options);
}

bool DesignerUi::add_component_fields(plainroot_ui_widget* parent) {
  if (!add_bundled_icon_field(parent, icon_, _("Bundled icon")) ||
      !add_appearance_field(parent, fab_size_, _("FAB size"),
          std::array<std::string_view, 3>{_("Automatic"), _("Standard"), _("Large")})) return false;
  const std::string_view automatic = _("Automatic");
  const std::array<std::string_view, label_typography.size() / type_sizes + 1> families{
      automatic, _("Display"), _("Headline"), _("Title"), _("Body"), _("Label")};
  const std::array<std::string_view, type_sizes> sizes{_("Large"), _("Medium"), _("Small")};
  const std::array<std::string_view, button_styles.size() + 1> styles{
      automatic, _("Filled"), _("Filled tonal"), _("Outlined"), _("Elevated"), _("Text")};
  const std::array<std::string_view, card_variants.size() + 1> variants{
      automatic, _("Filled"), _("Outlined"), _("Elevated")};
  const std::array<std::string_view, callout_tones.size() + 1> tones{
      automatic, _("Information"), _("Success"), _("Warning"), _("Error")};
  const std::array<std::string_view, divider_orientations.size() + 1> orientations{
      automatic, _("Horizontal"), _("Vertical")};
  if (!add_appearance_field(parent, typography_, _("Typography"), families) ||
      !add_appearance_field(parent, type_size_, _("Type size"), sizes) ||
      !add_appearance_field(parent, button_style_, _("Button style"), styles) ||
      !add_appearance_field(parent, card_variant_, _("Card style"), variants) ||
      !add_appearance_field(parent, list_item_variant_, _("List item height"),
          std::array<std::string_view, list_item_variants.size() + 1>{
              automatic, _("One line"), _("Two lines"), _("Three lines")}) ||
      !add_appearance_field(parent, callout_tone_, _("Callout tone"), tones) ||
      !add_appearance_field(parent, divider_orientation_, _("Divider orientation"), orientations) ||
      !add_appearance_field(parent, progress_shape_, _("Progress shape"),
          std::array<std::string_view, 3>{_("Automatic"), _("Linear"), _("Circular")}))
    return false;
  const std::array<std::string_view, alignment_options.size()> inline_positions{
      _("Stretch"), _("Start"), _("Center"), _("End")};
  const std::array<std::string_view, alignment_options.size()> block_positions{
      _("Stretch"), _("Top"), _("Center"), _("Bottom")};
  const std::array<std::string_view, axis_options.size()> axes{_("Vertical"), _("Horizontal")};
  const std::array<std::string_view, toolbar_last_item_options.size()> toolbar_items{
      _("In flow"), _("Align to end")};
  const std::array<std::string_view, page_transition_options.size()> page_transitions{
      _("Instant"), _("Crossfade")};
  if (!add_appearance_field(parent, layout_fields_[0], _("Horizontal alignment"), inline_positions) ||
      !add_appearance_field(parent, layout_fields_[1], _("Vertical alignment"), block_positions) ||
      !add_appearance_field(parent, layout_fields_[2], _("Compact layout axis"), axes) ||
      !add_appearance_field(parent, layout_fields_[3], _("Expanded layout axis"), axes) ||
      !add_appearance_field(parent, layout_fields_[4], _("Split axis"), axes) ||
      !add_appearance_field(parent, layout_fields_[5], _("Last toolbar item"), toolbar_items) ||
      !add_appearance_field(parent, layout_fields_[6], _("Page transition"), page_transitions))
    return false;
  const std::string_view tab_caption = _("Initial tab");
  initial_tab_.group = plainroot_ui_form_field_create_v1(context_,
      tab_caption.data(), text_length(tab_caption), nullptr, 0, 4, 0);
  const std::string_view page_caption = _("Initial page");
  initial_page_.group = plainroot_ui_form_field_create_v1(context_,
      page_caption.data(), text_length(page_caption), nullptr, 0, 4, 0);
  const std::string_view header = _("Header action");
  header_action_.group = plainroot_ui_form_field_create_v1(context_, header.data(), text_length(header), nullptr, 0, 4, 0);
  const std::string_view leading = _("Leading action");
  leading_action_.group = plainroot_ui_form_field_create_v1(context_, leading.data(), text_length(leading), nullptr, 0, 4, 0);
  const std::string_view expanded = _("Initially expanded");
  initially_expanded_ = plainroot_ui_switch_create_v1(context_, expanded.data(), text_length(expanded), 0, 0, nullptr, nullptr);
  const std::string_view enabled = _("Action enabled");
  action_enabled_ = plainroot_ui_switch_create_v1(context_, enabled.data(), text_length(enabled), 1, 0, nullptr, nullptr);
  if (!add_child(parent, initial_tab_.group) || !add_child(parent, initial_page_.group) ||
      !add_child(parent, header_action_.group) || !add_child(parent, initially_expanded_) ||
      !add_child(parent, leading_action_.group) || !add_child(parent, action_enabled_) ||
      !add_property(parent, page_key_, _("Page binding"), maximum_action_bytes) ||
      plainroot_ui_widget_set_text_direction_v1(page_key_.input, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK)
    return false;
  const std::array<std::string_view, integer_properties.size()> captions{
      _("Spacing"), _("Spacing"), _("Padding size"), _("Columns"), _("Minimum column width"),
      _("Compact breakpoint"), _("Visible lines"), _("Maximum text bytes"), _("Flex weight"),
      _("Scroll viewport width"), _("Scroll viewport height"), _("Fixed content width"),
      _("Fixed content height"), _("Row spacing"), _("First pane percentage"),
      _("First pane minimum"), _("Second pane minimum"), _("Divider size"), _("Initial percentage"),
      _("Page count"), _("Initial page index"), _("Image width"), _("Image height"), _("Icon size")};
  for (std::size_t index = 0; index < captions.size(); ++index) {
    auto& field = integer_fields_[index];
    const auto digits = integer_properties[index].maximum == UINT32_MAX ? 10U : 4U;
    if (!add_property(parent, field, captions[index], digits) ||
        plainroot_ui_widget_set_text_direction_v1(field.input, PLAINROOT_UI_TEXT_LTR) !=
            PLAINROOT_UI_RESULT_OK) return false;
  }
  const std::array<std::string_view, numeric_values.size()> range_captions{
      _("Minimum value"), _("Maximum value"), _("Step"), _("Starting value")};
  for (std::size_t index = 0; index < range_captions.size(); ++index) {
    auto& field = numeric_fields_[index];
    if (!add_property(parent, field, range_captions[index], 32) ||
        plainroot_ui_widget_set_text_direction_v1(field.input, PLAINROOT_UI_TEXT_LTR) !=
            PLAINROOT_UI_RESULT_OK) return false;
  }
  return add_property(parent, numeric_key_, _("Shared numeric binding"), maximum_action_bytes) &&
      add_property(parent, required_message_, _("Required field message"), maximum_label_bytes) &&
      add_property(parent, form_description_, _("Supporting text"), maximum_form_description_bytes, true) &&
      add_appearance_field(parent, form_input_type_, _("Input type"),
          std::array<std::string_view, 2>{_("Text field"), _("Text area")}) &&
      add_property(parent, slot_name_, _("Slot ID"), maximum_action_bytes) &&
      add_appearance_field(parent, slot_preview_, _("Slot preview"),
          std::array<std::string_view, slot_preview_tokens.size()>{_("Empty"),
            builtin_widget(SlotPreview::workspace_tree).name, builtin_widget(SlotPreview::editor).name,
            builtin_widget(SlotPreview::canvas).name}) &&
      add_property(parent, slot_sample_, _("Sample editor text"), maximum_value_bytes, true) &&
      plainroot_ui_widget_set_text_direction_v1(slot_name_.input, PLAINROOT_UI_TEXT_LTR) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_text_direction_v1(numeric_key_.input, PLAINROOT_UI_TEXT_LTR) ==
          PLAINROOT_UI_RESULT_OK;
}

void DesignerUi::refresh_component_fields(const Node& node) {
  const auto& document = history_.document();
  const auto* parent = find_node(document, node.parent);
  const bool menu_in_bar = node.kind == Kind::menu_button && parent && parent->kind == Kind::app_bar;
  const bool enabled_field = supports_disabled(document, node);
  (void)plainroot_ui_widget_set_visible_v1(leading_action_.group, node.kind == Kind::app_bar);
  (void)plainroot_ui_widget_set_visible_v1(action_enabled_, enabled_field);
  if (enabled_field) (void)plainroot_ui_switch_set_checked_v1(action_enabled_, !node.disabled);
  if (node.kind == Kind::app_bar &&
      !refresh_child_choice(leading_action_, node, _("Leading action"), _("No leading action"), node.header_action))
    status(_("Could not update the design view."));
  refresh_picker_fields(node);
  refresh_rich_text_fields(node);
  refresh_table_fields(node);
  refresh_repeat_fields(node);
  refresh_media_fields(node);
  (void)plainroot_ui_widget_set_visible_v1(icon_.group, supports_icon(node.kind));
  if (supports_icon(node.kind)) {
    (void)plainroot_ui_dropdown_set_value_v1(icon_.input, static_cast<std::int32_t>(bundled_icon_id(node.icon)));
    (void)plainroot_ui_form_field_set_error_v1(icon_.group, "", 0);
  }
  const auto refresh_text = [](const Property& field, bool visible, std::string_view text) {
    (void)plainroot_ui_widget_set_visible_v1(field.group, visible);
    if (visible) {
      replace_text(field.input, text);
      (void)plainroot_ui_form_field_set_error_v1(field.group, "", 0);
    }
  };
  refresh_text(tooltip_text_, supports_tooltip(node.kind), node.tooltip.text);
  refresh_text(tooltip_support_, supports_tooltip(node.kind), node.tooltip.supporting_text);
  refresh_text(badge_description_, supports_badge(node.kind), node.badge.description);
  refresh_text(badge_label_, supports_badge(node.kind), node.badge.label);
  const bool filter = node.kind == Kind::filter_chip;
  (void)plainroot_ui_widget_set_visible_v1(selection_indicator_, filter);
  if (filter)
    (void)plainroot_ui_switch_set_checked_v1(selection_indicator_, !node.hide_selection_indicator);
  (void)plainroot_ui_widget_set_visible_v1(typography_.group, node.kind == Kind::label);
  (void)plainroot_ui_widget_set_visible_v1(type_size_.group, node.kind == Kind::label);
  const auto* option = appearance_option(node);
  for (const auto& [kind, field] : {std::pair{Kind::button, &button_style_},
           std::pair{Kind::card, &card_variant_}, std::pair{Kind::callout, &callout_tone_},
           std::pair{Kind::divider, &divider_orientation_}, std::pair{Kind::progress_indicator, &progress_shape_},
           std::pair{Kind::fab, &fab_size_}, std::pair{Kind::list_item, &list_item_variant_}}) {
    const bool visible = node.kind == kind || (kind == Kind::button && node.kind == Kind::split_button);
    (void)plainroot_ui_widget_set_visible_v1(field->group, visible);
    if (visible) {
      const auto options = appearance_options(kind);
      const auto selected = option ? static_cast<std::int32_t>(option - options.data() + 1) : 0;
      (void)plainroot_ui_dropdown_set_value_v1(field->input, selected);
    }
  }
  const bool progress = node.kind == Kind::progress_indicator;
  (void)plainroot_ui_widget_set_visible_v1(progress_key_.group, progress);
  if (progress) {
    replace_text(progress_key_.input, node.progress_key);
    (void)plainroot_ui_form_field_set_error_v1(progress_key_.group, "", 0);
  }
  if (node.kind == Kind::label) {
    const auto index = option ? static_cast<std::int32_t>(option - label_typography.data()) : 0;
    (void)plainroot_ui_dropdown_set_value_v1(typography_.input, option ? index / type_sizes + 1 : 0);
    (void)plainroot_ui_dropdown_set_value_v1(type_size_.input, index % type_sizes);
    (void)plainroot_ui_widget_set_enabled_v1(type_size_.input, option != nullptr);
  }
  for (std::size_t index = 0; index < layout_choices.size(); ++index) {
    const auto& layout_choice = layout_choices[index];
    const auto& field = layout_fields_[index];
    const bool visible = node.kind == layout_choice.kind;
    (void)plainroot_ui_widget_set_visible_v1(field.group, visible);
    if (visible) {
      const auto selected = layout_choice.selected(node) - layout_choice.options.data();
      (void)plainroot_ui_dropdown_set_value_v1(field.input, static_cast<std::int32_t>(selected));
    }
  }
  for (std::size_t index = 0; index < integer_properties.size(); ++index) {
    const auto& descriptor = integer_properties[index];
    const auto& field = integer_fields_[index];
    const bool visible = integer_property_applies(descriptor, node.kind) &&
        !(menu_in_bar && descriptor.value == &Node::flex);
    (void)plainroot_ui_widget_set_visible_v1(field.group, visible);
    if (visible) {
      replace_text(field.input, std::to_string(node.*descriptor.value));
      (void)plainroot_ui_form_field_set_error_v1(field.group, "", 0);
    }
  }
  const bool numeric = is_numeric(node.kind);
  for (std::size_t index = 0; index < numeric_values.size(); ++index) {
    const auto& field = numeric_fields_[index];
    (void)plainroot_ui_widget_set_visible_v1(field.group, numeric);
    if (numeric) {
      std::array<char, 64> bytes{};
      const auto converted = std::to_chars(bytes.data(), bytes.data() + bytes.size(),
                                            node.numeric.*numeric_values[index]);
      if (converted.ec == std::errc{}) replace_text(field.input, {bytes.data(), converted.ptr});
      (void)plainroot_ui_form_field_set_error_v1(field.group, "", 0);
    }
  }
  (void)plainroot_ui_widget_set_visible_v1(numeric_key_.group, numeric);
  const bool form = node.kind == Kind::form_field;
  (void)plainroot_ui_widget_set_visible_v1(required_message_.group, form || node.kind == Kind::validated_text);
  (void)plainroot_ui_widget_set_visible_v1(form_description_.group, form);
  (void)plainroot_ui_widget_set_visible_v1(form_input_type_.group, form);
  if (form) {
    replace_text(form_description_.input, node.form_description);
    (void)plainroot_ui_form_field_set_error_v1(form_description_.group, "", 0);
    (void)plainroot_ui_form_field_set_error_v1(form_input_type_.group, "", 0);
    const auto children = children_of(history_.document(), node.id);
    if (!children.empty())
      (void)plainroot_ui_dropdown_set_value_v1(form_input_type_.input, children.front()->kind == Kind::text_area);
  }
  replace_text(numeric_key_.input, node.numeric.key);
  replace_text(required_message_.input, node.required_message);
  (void)plainroot_ui_form_field_set_error_v1(numeric_key_.group, "", 0);
  (void)plainroot_ui_form_field_set_error_v1(required_message_.group, "", 0);
  (void)plainroot_ui_widget_set_visible_v1(slot_name_.group, node.kind == Kind::slot);
  (void)plainroot_ui_widget_set_visible_v1(slot_preview_.group, node.kind == Kind::slot);
  (void)plainroot_ui_widget_set_visible_v1(slot_sample_.group,
      node.kind == Kind::slot && node.slot_preview == SlotPreview::editor);
  if (node.kind == Kind::slot) {
    replace_text(slot_name_.input, node.value);
    replace_text(slot_sample_.input, node.slot_sample);
    (void)plainroot_ui_dropdown_set_value_v1(slot_preview_.input, static_cast<std::int32_t>(node.slot_preview));
  }
  (void)plainroot_ui_form_field_set_error_v1(slot_name_.group, "", 0);
  (void)plainroot_ui_form_field_set_error_v1(slot_sample_.group, "", 0);
  refresh_selection_fields(node);
  const bool has_binding = has_page_binding(node.kind);
  refresh_text(previous_label_, is_paged_widget(node.kind), node.previous_label);
  refresh_text(next_label_, is_paged_widget(node.kind), node.next_label);
  (void)plainroot_ui_widget_set_visible_v1(page_key_.group, has_binding);
  if (has_binding) {
    replace_text(page_key_.input, page_binding(node));
    (void)plainroot_ui_form_field_set_error_v1(page_key_.group, "", 0);
  }
  if (!refresh_initial_page(node)) status(_("Could not update the design view."));
  const bool disclosure = node.kind == Kind::disclosure;
  (void)plainroot_ui_widget_set_visible_v1(header_action_.group, disclosure);
  (void)plainroot_ui_widget_set_visible_v1(initially_expanded_, disclosure);
  if (disclosure) {
    (void)plainroot_ui_switch_set_checked_v1(initially_expanded_, node.expanded);
    if (!refresh_child_choice(header_action_, node, _("Header action"), _("No header action"),
                              node.header_action, Kind::button))
      status(_("Could not update the design view."));
  }
}

bool DesignerUi::field_error(const Property& field, std::string_view message) {
  set_field_error(field, message);
  (void)plainroot_ui_widget_accessibility_perform_action_v1(field.input,
      PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  status(message);
  return false;
}

bool DesignerUi::read_component_fields(Document& document, Node& node) {
  const auto* parent = find_node(document, node.parent);
  const bool menu_in_bar = node.kind == Kind::menu_button && parent && parent->kind == Kind::app_bar;
  if (!read_repeat_fields(document, node)) return false;
  if (node.kind == Kind::table && !read_table_fields(node)) return false;
  if (is_media(node.kind) && !read_media_fields(node)) return false;
  if (is_date_time_picker(node.kind) && !read_picker_fields(document, node)) return false;
  if (node.kind == Kind::rich_text) {
    node.spans = span_draft_;
    if (!read_span(node.spans)) return false;
  }
  if (supports_icon(node.kind)) {
    const auto selected = choice(icon_.input);
    const auto* name = selected > 0 ? plainroot_ui_icon_name_v1(static_cast<std::uint32_t>(selected)) : nullptr;
    const bool optional = node.kind == Kind::extended_fab || (node.kind == Kind::menu_button && !menu_in_bar);
    if (!name && (selected != 0 || !optional))
      return field_error(icon_, _("Choose a bundled icon."));
    node.icon = name ? name : "";
  }
  if (supports_disabled(document, node)) {
    std::uint32_t enabled = 0;
    if (plainroot_ui_switch_get_checked_v1(action_enabled_, &enabled) != PLAINROOT_UI_RESULT_OK) return false;
    node.disabled = enabled == 0;
  }
  if (node.kind == Kind::app_bar) {
    const auto action = choice(leading_action_.input);
    if (action < 0 || (action == 0 && children_of(document, node.id).size() > 2))
      return field_error(leading_action_, _("Choose a leading action before adding a third app bar action."));
    node.header_action = action;
  }
  if (node.kind == Kind::filter_chip) {
    std::uint32_t show = 0;
    if (plainroot_ui_switch_get_checked_v1(selection_indicator_, &show) != PLAINROOT_UI_RESULT_OK) return false;
    node.hide_selection_indicator = show == 0;
  }
  if (supports_tooltip(node.kind)) {
    node.tooltip.text = field_text(tooltip_text_.input);
    node.tooltip.supporting_text = field_text(tooltip_support_.input);
    if (!valid_tooltip({node.tooltip.text, {}}) ||
        (node.tooltip.text.empty() && !node.tooltip.supporting_text.empty()))
      return field_error(tooltip_text_, _("Enter a single line of tooltip text or a title."));
    if (!valid_tooltip(node.tooltip))
      return field_error(tooltip_support_, _("Use spaces and line breaks in tooltip details."));
  }
  if (supports_badge(node.kind)) {
    node.badge.description = field_text(badge_description_.input);
    node.badge.label = field_text(badge_label_.input);
    if (!valid_badge({node.badge.description, {}}) ||
        (node.badge.description.empty() && !node.badge.label.empty()))
      return field_error(badge_description_, _("Describe the status indicated by this badge."));
    if (!valid_badge(node.badge))
      return field_error(badge_label_, _("Enter a short, single-line badge label."));
  }
  if (node.kind == Kind::disclosure) {
    const auto action = choice(header_action_.input);
    if (action < 0) return field_error(header_action_, _("Choose a header action."));
    std::uint32_t expanded = 0;
    if (plainroot_ui_switch_get_checked_v1(initially_expanded_, &expanded) != PLAINROOT_UI_RESULT_OK) return false;
    node.header_action = action;
    node.expanded = expanded != 0;
  }
  if (has_authored_pages(node.kind)) {
    const bool tabs = node.kind == Kind::tabs;
    const auto& initial = tabs ? initial_tab_ : initial_page_;
    const auto selected = choice(initial.input);
    if (selected < 0)
      return field_error(initial, tabs ? _("Choose an initial tab.") : _("Choose an initial page."));
    node.initial_page = selected;
  }
  if (has_page_binding(node.kind)) {
    const auto key = field_text(page_key_.input);
    node.page_key = key == "page_" + std::to_string(node.id) ? std::string_view{} : key;
    const auto binding = page_binding(node);
    const bool used = std::ranges::any_of(document.nodes, [&](const Node& peer) {
      return peer.id != node.id && has_page_binding(peer.kind) && page_binding(peer) == binding;
    });
    if (used || !valid_numeric_key(node.page_key))
      return field_error(page_key_, _("Use a unique page binding with letters, digits, and underscores."));
    (void)plainroot_ui_form_field_set_error_v1(page_key_.group, "", 0);
  }
  if (node.kind == Kind::label) {
    const auto family = choice(typography_.input);
    const auto size = choice(type_size_.input);
    if (family < 0 || family > static_cast<std::int32_t>(label_typography.size()) / type_sizes ||
        size < 0 || size >= type_sizes) return false;
    node.appearance = family == 0 ? std::string_view{} :
        label_typography[static_cast<std::size_t>((family - 1) * type_sizes + size)].token;
  }
  for (const auto& [kind, field] : {std::pair{Kind::button, &button_style_},
           std::pair{Kind::card, &card_variant_}, std::pair{Kind::callout, &callout_tone_},
           std::pair{Kind::divider, &divider_orientation_}, std::pair{Kind::progress_indicator, &progress_shape_},
           std::pair{Kind::fab, &fab_size_}, std::pair{Kind::list_item, &list_item_variant_}}) {
    if (kind != node.kind && !(kind == Kind::button && node.kind == Kind::split_button)) continue;
    const auto options = appearance_options(kind);
    const auto selected = choice(field->input);
    if (selected < 0 || static_cast<std::size_t>(selected) > options.size()) return false;
    node.appearance = selected == 0 ? std::string_view{} :
        options[static_cast<std::size_t>(selected - 1)].token;
  }
  if (node.kind == Kind::progress_indicator) {
    node.progress_key = field_text(progress_key_.input);
    if (!valid_numeric_key(node.progress_key))
      return field_error(progress_key_, _("Start with a letter or underscore. Use letters, digits, and underscores."));
    if (std::ranges::any_of(document.nodes, [&](const Node& peer) {
          return peer.id != node.id && peer.kind == Kind::progress_indicator &&
              progress_binding(peer) == progress_binding(node);
        }))
      return field_error(progress_key_, _("This progress binding is already in use."));
  }
  for (std::size_t index = 0; index < layout_choices.size(); ++index) {
    const auto& descriptor = layout_choices[index];
    if (node.kind != descriptor.kind) continue;
    const auto selected = choice(layout_fields_[index].input);
    if (selected < 0 || static_cast<std::size_t>(selected) >= descriptor.options.size()) return false;
    descriptor.set(node, descriptor.options[static_cast<std::size_t>(selected)]);
  }
  for (std::size_t index = 0; index < integer_properties.size(); ++index) {
    const auto& descriptor = integer_properties[index];
    if (!integer_property_applies(descriptor, node.kind) || (menu_in_bar && descriptor.value == &Node::flex))
      continue;
    const auto& field = integer_fields_[index];
    const auto text = field_text(field.input);
    unsigned amount = 0;
    const auto parsed = text.empty() ? std::from_chars_result{} :
        std::from_chars(text.data(), text.data() + text.size(), amount);
    if (text.empty() || parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() ||
        amount < descriptor.minimum || amount > descriptor.maximum) {
      std::array<char, 256> message{};
      std::snprintf(message.data(), message.size(), _("Enter a whole number from %u to %u."),
                    descriptor.minimum, descriptor.maximum);
      return field_error(field, message.data());
    }
    node.*descriptor.value = amount;
    (void)plainroot_ui_form_field_set_error_v1(field.group, "", 0);
  }
  if (is_paged_widget(node.kind)) {
    node.previous_label = field_text(previous_label_.input);
    node.next_label = field_text(next_label_.input);
    if (!valid_label(node.previous_label)) return field_error(previous_label_, _("Enter a navigation label."));
    if (!valid_label(node.next_label)) return field_error(next_label_, _("Enter a navigation label."));
  }
  if (node.kind == Kind::pagination && node.page_index != 0 && node.page_index >= node.page_count) {
    const auto field = std::ranges::find(integer_properties, &Node::page_index, &IntegerProperty::value);
    return field_error(integer_fields_[static_cast<std::size_t>(field - integer_properties.begin())],
        _("Use zero for an empty pagination or an index below the page count."));
  }
  if ((node.content_width == 0) != (node.content_height == 0)) {
    const auto missing = node.content_width == 0 ? &Node::content_width : &Node::content_height;
    const auto field = std::ranges::find(integer_properties, missing, &IntegerProperty::value);
    return field_error(integer_fields_[static_cast<std::size_t>(field - integer_properties.begin())],
                       _("Set both fixed content dimensions, or use zero for both."));
  }
  if (node.kind == Kind::validated_text || node.kind == Kind::form_field) {
    node.required_message = field_text(required_message_.input);
    if ((node.kind == Kind::validated_text || !node.required_message.empty()) && !valid_label(node.required_message))
      return field_error(required_message_, _("Enter a message for missing input."));
  }
  if (node.kind == Kind::form_field) {
    node.form_description = field_text(form_description_.input);
    if (!valid_form_description(node.form_description))
      return field_error(form_description_, _("Use spaces and line breaks in supporting text."));
    const auto child = std::ranges::find(document.nodes, node.id, &Node::parent);
    const auto input_type = choice(form_input_type_.input);
    if (child == document.nodes.end() || input_type < 0) return false;
    const auto kind = input_type == 0 ? Kind::text_field : Kind::text_area;
    if (kind != child->kind) {
      if (kind == Kind::text_field && child->value.find_first_of("\n\t") != std::string::npos)
        return field_error(form_input_type_, _("Remove line breaks and tabs before switching to a text field."));
      if (child->label == _("Text field") || child->label == _("Text area"))
        child->label = kind == Kind::text_area ? _("Text area") : _("Text field");
      child->kind = kind;
      child->max_bytes = maximum_value_bytes;
      child->visible_lines = Node{}.visible_lines;
      child->placeholder.clear();
    }
  }
  if (node.kind == Kind::paragraph && node.value.empty())
    return field_error(multiline_, _("Enter paragraph text."));
  if (node.kind == Kind::paragraph && !valid_paragraph_text(node.value))
    return field_error(multiline_, _("Use spaces and line breaks in paragraph text."));
  if (node.kind == Kind::code_block && !valid_paragraph_text(node.value))
    return field_error(multiline_, _("Enter source code using spaces and line breaks."));
  if (has_placeholder(node.kind)) {
    if (node.value.size() > node.max_bytes)
      return field_error(node.kind == Kind::text_area ? multiline_ : sample_, _("The text exceeds the byte limit."));
    if (!node.placeholder.empty() && !valid_label(node.placeholder))
      return field_error(placeholder_, _("Enter a single-line placeholder."));
  }
  if (is_field_variant(node.kind) && !node.action.empty() && !valid_action_id(node.action))
    return field_error(submit_action_, _("Use lowercase letters, digits, dots, underscores, or hyphens."));
  if (has_selection_options(node.kind)) {
    node.selection = selection_draft_;
    if (node.kind == Kind::navigation_drawer) {
      std::uint32_t compact = 0;
      if (plainroot_ui_switch_get_checked_v1(compact_drawer_, &compact) != PLAINROOT_UI_RESULT_OK) return false;
      node.selection.compact = compact != 0;
    }
    auto selected = edited_option_;
    return read_option_fields(node.selection, selected);
  }
  if (node.kind == Kind::slot) {
    node.value = field_text(slot_name_.input);
    if (node.value.empty() || !valid_numeric_key(node.value))
      return field_error(slot_name_, _("Start with a letter or underscore. Use letters, digits, and underscores."));
    if (std::ranges::any_of(document.nodes, [&](const Node& peer) {
          return peer.id != node.id && ((peer.kind == Kind::slot && peer.value == node.value) ||
              (peer.kind == Kind::markdown && slot_id(peer.id) == node.value));
        })) return field_error(slot_name_, _("Each slot needs a unique ID in this view."));
    const auto preview = choice(slot_preview_.input);
    if (preview < 0 || static_cast<std::size_t>(preview) >= slot_preview_tokens.size()) return false;
    node.slot_preview = static_cast<SlotPreview>(preview);
    node.slot_sample = node.slot_preview == SlotPreview::editor ? field_text(slot_sample_.input) : std::string_view{};
    if (!node.slot_sample.empty() && !valid_paragraph_text(node.slot_sample))
      return field_error(slot_sample_, _("Use spaces and line breaks in sample editor text."));
  }
  if (!is_numeric(node.kind)) return true;

  const std::string previous_key = node.numeric.key;
  for (std::size_t index = 0; index < numeric_values.size(); ++index) {
    const auto& field = numeric_fields_[index];
    const auto text = field_text(field.input);
    if (text.empty()) return field_error(field, _("Enter a number."));
    auto& number = node.numeric.*numeric_values[index];
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), number);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size())
      return field_error(field, _("Enter a number."));
    (void)plainroot_ui_form_field_set_error_v1(field.group, "", 0);
  }
  if (!valid_numeric(node.numeric))
    return field_error(numeric_fields_.back(), _("Set a valid range, a positive step, and an aligned starting value."));
  node.numeric.key = field_text(numeric_key_.input);
  if (!valid_numeric_key(node.numeric.key))
    return field_error(numeric_key_, _("Start with a letter or underscore. Use letters, digits, and underscores."));
  if (node.numeric.key.empty()) return true;
  for (auto& peer : document.nodes) {
    if (peer.id == node.id || !is_numeric(peer.kind) || peer.numeric.key != node.numeric.key) continue;
    if (node.numeric.key == previous_key) peer.numeric = node.numeric;
    else if (peer.numeric != node.numeric)
      return field_error(numeric_key_, _("This binding already uses a different range or starting value."));
  }
  return true;
}

bool DesignerUi::build_side_sheet(plainroot_ui_widget* parent) {
  auto* edge = plainroot_ui_alignment_create_v1(
      context_, PLAINROOT_UI_ALIGN_END, PLAINROOT_UI_ALIGN_STRETCH, 0);
  sheet_anchor_ = edge;
  sheet_parent_ = parent;
  sheet_surface_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  auto* header_pad = plainroot_ui_padding_create_v1(context_, 16, 8, 8, 8, 0);
  auto* header = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_HORIZONTAL, 8, 0);
  auto* title_slot = plainroot_ui_alignment_create_v1(
      context_, PLAINROOT_UI_ALIGN_STRETCH, PLAINROOT_UI_ALIGN_CENTER, 1);
  sheet_title_ = heading(context_, _("View settings"), PLAINROOT_UI_LABEL_TITLE_LARGE);
  if (!add_child(parent, edge) || !add_child(edge, sheet_surface_) ||
      !add_child(sheet_surface_, header_pad) || !add_child(header_pad, header) ||
      !add_child(header, title_slot) || !add_child(title_slot, sheet_title_) ||
      !add_child(header, icon_button(Command::close_sheet, PLAINROOT_UI_ICON_CLOSE, _("Close side sheet"))))
    return false;
  (void)plainroot_ui_widget_set_style_classes_v1(sheet_surface_, "side-sheet", 10);
  (void)plainroot_ui_widget_set_corner_radius_v1(sheet_surface_, 16);
  (void)plainroot_ui_widget_set_surface_color_role_v1(sheet_surface_, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_LOW_V3);

  sheet_scroll_ = plainroot_ui_vertical_scroll_area_create_v1(context_, 328, 0, 1);
  sheet_body_padding_ = plainroot_ui_padding_create_v1(context_, 16, 4, 16, 16, 0);
  auto* body = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  view_settings_ = plainroot_ui_alignment_create_v1(
      context_, PLAINROOT_UI_ALIGN_START, PLAINROOT_UI_ALIGN_CENTER, 0);
  const std::string_view outlines = _("Widget outlines");
  outlines_ = plainroot_ui_chip_create_v2(context_, PLAINROOT_UI_CHIP_FILTER,
      outlines.data(), text_length(outlines), 0, 1, 0, outlines_changed, this);
  properties_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0);
  problems_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  property_widget_name_ = heading(context_, "");
  if (!add_child(sheet_surface_, sheet_scroll_) || !add_child(sheet_scroll_, sheet_body_padding_) ||
      !add_child(sheet_body_padding_, body) || !add_child(body, view_settings_) ||
      !add_child(view_settings_, outlines_) || !add_child(body, properties_) ||
      !build_project_settings(body) || !build_view_removal(body) || !build_instance_properties(body) ||
      !build_import_report(body) || !build_proposal_review(body) ||
      !build_move_panel(body) || !add_child(body, problems_host_) ||
      !add_child(properties_, property_widget_name_) ||
      plainroot_ui_label_set_overflow_tooltip_v1(property_widget_name_, 1) != PLAINROOT_UI_RESULT_OK ||
      !add_property(properties_, caption_, _("Widget label"), maximum_label_bytes) ||
      !add_property(properties_, sample_, _("Initial text"), maximum_value_bytes) ||
      !add_property(properties_, multiline_, _("Text"), maximum_value_bytes, true) ||
      !add_property(properties_, placeholder_, _("Placeholder"), maximum_label_bytes) ||
      !add_property(properties_, markdown_, _("Sample Markdown"), maximum_value_bytes, true) ||
      !add_property(properties_, action_name_, _("Action ID"), maximum_action_bytes) ||
      !add_property(properties_, secondary_action_, _("Secondary action ID"), maximum_action_bytes) ||
      !add_property(properties_, submit_action_, _("Enter action ID"), maximum_action_bytes) ||
      !add_property(properties_, progress_key_, _("Progress binding"), maximum_action_bytes) ||
      !add_property(properties_, previous_label_, _("Previous button label"), maximum_label_bytes) ||
      !add_property(properties_, next_label_, _("Next button label"), maximum_label_bytes) ||
      !add_property(properties_, tooltip_text_, _("Tooltip text or title"), maximum_label_bytes) ||
      !add_property(properties_, tooltip_support_, _("Tooltip details"), maximum_tooltip_support_bytes, true) ||
      !add_property(properties_, badge_description_, _("Badge description"), maximum_label_bytes) ||
      !add_property(properties_, badge_label_, _("Badge label"), maximum_badge_label_bytes) ||
      !add_component_fields(properties_) || !add_picker_fields(properties_) || !add_rich_text_fields(properties_) ||
      !add_media_fields(properties_) || !add_table_fields(properties_) || !add_repeat_fields(properties_) ||
      !build_selection_fields(properties_))
    return false;
  (void)plainroot_ui_widget_set_text_direction_v1(action_name_.input, PLAINROOT_UI_TEXT_LTR);
  (void)plainroot_ui_widget_set_text_direction_v1(secondary_action_.input, PLAINROOT_UI_TEXT_LTR);
  (void)plainroot_ui_widget_set_text_direction_v1(submit_action_.input, PLAINROOT_UI_TEXT_LTR);
  (void)plainroot_ui_widget_set_text_direction_v1(progress_key_.input, PLAINROOT_UI_TEXT_LTR);
  const std::string_view checked = _("Initially on");
  checked_ = plainroot_ui_switch_create_v1(context_, checked.data(), text_length(checked),
                                         0, 0, nullptr, nullptr);
  const std::string_view indicator = _("Show selection indicator");
  selection_indicator_ = plainroot_ui_switch_create_v1(context_, indicator.data(), text_length(indicator),
                                                        1, 0, nullptr, nullptr);
  if (!add_child(properties_, checked_) || !add_child(properties_, selection_indicator_) ||
      !add_child(properties_, button(Command::apply, _("Apply properties"),
                                      PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL)) ||
      !add_child(properties_, button(Command::discard_property_edits, _("Discard property edits"))))
    return false;
  auto* apply = buttons_[static_cast<std::size_t>(Command::apply)];
  auto* discard = buttons_[static_cast<std::size_t>(Command::discard_property_edits)];
  auto* close = buttons_[static_cast<std::size_t>(Command::close_sheet)];
  (void)plainroot_ui_widget_set_flex_v1(apply, 0);
  (void)plainroot_ui_widget_set_flex_v1(discard, 0);
  for (auto* widget : {sheet_surface_, caption_.input, sample_.input, multiline_.input, placeholder_.input, markdown_.input,
                       action_name_.input, secondary_action_.input, submit_action_.input, progress_key_.input, numeric_key_.input,
                       required_message_.input, form_description_.input, slot_name_.input, slot_sample_.input,
                       previous_label_.input, next_label_.input,
                       tooltip_text_.input, tooltip_support_.input, badge_description_.input, badge_label_.input,
                       checked_, selection_indicator_, initially_expanded_, action_enabled_, outlines_, apply, discard, close}) {
    if (plainroot_ui_widget_set_input_callbacks_v1(widget, overlay_input, nullptr, nullptr, this) !=
        PLAINROOT_UI_RESULT_OK)
      return false;
  }
  for (const auto& field : integer_fields_)
    if (plainroot_ui_widget_set_input_callbacks_v1(field.input, overlay_input, nullptr, nullptr, this) !=
        PLAINROOT_UI_RESULT_OK) return false;
  for (const auto& field : numeric_fields_)
    if (plainroot_ui_widget_set_input_callbacks_v1(field.input, overlay_input, nullptr, nullptr, this) !=
        PLAINROOT_UI_RESULT_OK) return false;
  return plainroot_ui_widget_set_visible_v1(sheet_surface_, 0) == PLAINROOT_UI_RESULT_OK;
}

bool DesignerUi::build_component_actions(plainroot_ui_widget* parent) {
  auto* inset = plainroot_ui_padding_create_v1(context_, 16, 0, 16, 16, 0);
  auto* anchor = plainroot_ui_alignment_create_v1(
      context_, PLAINROOT_UI_ALIGN_CENTER, PLAINROOT_UI_ALIGN_END, 0);
  auto* surface = plainroot_ui_card_create_v1(context_, PLAINROOT_UI_CARD_ELEVATED, 0);
  const std::string_view name = _("Selected widget actions");
  component_actions_ = plainroot_ui_toolbar_create_v1(context_, name.data(), text_length(name), 0);
  if (!add_child(parent, inset) || !add_child(inset, anchor) ||
      !add_child(anchor, surface) || !add_child(surface, component_actions_) ||
      !add_child(component_actions_, icon_button(Command::inspect, PLAINROOT_UI_ICON_EDIT, _("Inspect"))) ||
      !add_child(component_actions_, icon_button(Command::delete_component,
                                                PLAINROOT_UI_ICON_DELETE, _("Delete widget"))))
    return false;
  constexpr std::string_view appearance = "floating-actions";
  constexpr auto surface_role = PLAINROOT_UI_COLOR_SURFACE_CONTAINER_HIGH_V3;
  return plainroot_ui_widget_set_style_classes_v1(surface, appearance.data(),
          text_length(appearance)) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_corner_radius_v1(surface, 24) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_corner_radius_v1(component_actions_, 24) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_surface_color_role_v1(surface, surface_role) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_surface_color_role_v1(component_actions_, surface_role) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_input_callbacks_v1(component_actions_, overlay_input, nullptr, nullptr, this) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_visible_v1(component_actions_, 0) == PLAINROOT_UI_RESULT_OK;
}

void DesignerUi::show_sheet(Sheet page) {
  const bool problems = page == Sheet::problems;
  if ((problems ? !workspace_visible() : !preview_visible()) ||
      (page == Sheet::properties && !selected_node()) || (page == Sheet::instance && !find_instance(selection_)) ||
      (problems && !refresh_problems())) return;
  if (!place_sheet_in_preview(!problems)) return;
  cancel_drag();
  const bool properties = page == Sheet::properties;
  const bool application = page == Sheet::application;
  const bool removing_view = page == Sheet::view_removal;
  const bool editing_instance = page == Sheet::instance;
  const bool imported = page == Sheet::import_report;
  const bool proposal = page == Sheet::proposal;
  const bool moving = page == Sheet::move;
  const std::string_view title = properties ? _("Properties")
      : application ? _("Application settings") : removing_view ? _("Review view removal") :
      editing_instance ? _("Instance overrides") : imported ? _("Import report") :
      proposal ? _("Review proposed edits") : moving ? _("Move widget") :
      problems ? _("Problems") : _("View settings");
  replace_text(sheet_title_, title);
  (void)name_widget(sheet_surface_, title);
  (void)plainroot_ui_widget_set_visible_v1(view_settings_, page == Sheet::view_settings);
  (void)plainroot_ui_widget_set_visible_v1(properties_, properties);
  (void)plainroot_ui_widget_set_visible_v1(project_settings_, application);
  (void)plainroot_ui_widget_set_visible_v1(view_removal_, removing_view);
  (void)plainroot_ui_widget_set_visible_v1(instance_panel_, editing_instance);
  (void)plainroot_ui_widget_set_visible_v1(import_panel_, imported);
  (void)plainroot_ui_widget_set_visible_v1(proposal_review_, proposal);
  (void)plainroot_ui_widget_set_visible_v1(move_panel_, moving);
  (void)plainroot_ui_widget_set_visible_v1(problems_host_, problems);
  if (sheet_ != page) (void)plainroot_ui_scroll_area_set_offset_v1(sheet_scroll_, 0, 0);
  sheet_ = page;
  update_component_actions();
  (void)plainroot_ui_widget_set_visible_transition_v1(sheet_surface_, 1, &sheet_motion);
  auto* instance_focus = instance_fields_.empty() ? buttons_[static_cast<std::size_t>(Command::edit_definition)] :
      instance_fields_.front().override_switch;
  (void)plainroot_ui_widget_accessibility_perform_action_v1(
      properties ? caption_.input : application ? app_name_.input : editing_instance ? instance_focus :
      removing_view ? buttons_[static_cast<std::size_t>(Command::back_from_view_removal)] :
      imported ? buttons_[static_cast<std::size_t>(Command::view_import_source)] :
      proposal ? buttons_[static_cast<std::size_t>(Command::reject_proposal)] :
      moving ? move_picker_ : problems ? first_problem_ : outlines_,
      PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

void DesignerUi::dismiss_sheet(bool restore_focus) {
  if (sheet_ == Sheet::closed) return;
  const bool proposal = sheet_ == Sheet::proposal;
  const bool moving = sheet_ == Sheet::move;
  const bool instance = sheet_ == Sheet::instance;
  const bool return_to_file = sheet_ == Sheet::import_report || proposal;
  const auto trigger = sheet_ == Sheet::properties ? Command::inspect
      : sheet_ == Sheet::application || sheet_ == Sheet::view_removal ? Command::application_settings
      : sheet_ == Sheet::problems ? Command::show_problems : Command::view_settings;
  sheet_ = Sheet::closed;
  if (moving) {
    moving_node_ = 0;
    move_destinations_.clear();
  }
  if (proposal) restore_proposal_preview();
  if (return_to_file) update_component_actions();
  if (restore_focus) {
    (void)plainroot_ui_widget_set_visible_transition_v1(sheet_surface_, 0, &sheet_motion);
    if ((trigger == Command::inspect || trigger == Command::view_settings) &&
        !preview_visible() && workspace_view_ == WorkspaceView::code && focus_code_pane()) {
      inspect_origin_ = 0;
      return;
    }
    if (trigger == Command::inspect && inspect_origin_) {
      focus_inspected_row();
      return;
    }
    if ((!moving && !instance) || !blueprint_visible() ||
        plainroot_ui_tree_focus_node_v1(outline_, selection_) != PLAINROOT_UI_RESULT_OK) {
      (void)plainroot_ui_widget_accessibility_perform_action_v1(
          return_to_file ? file_menu_.button : moving ? edit_menu_.button : instance ? project_picker_ :
          buttons_[static_cast<std::size_t>(trigger)],
          PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
    }
  } else {
    (void)plainroot_ui_widget_set_visible_v1(sheet_surface_, 0);
  }
  inspect_origin_ = 0;
}

plainroot_ui_result_v1 DesignerUi::overlay_input(void* data, plainroot_ui_widget* widget,
    const plainroot_ui_event_v1* event, std::uint8_t* handled) {
  auto& self = *static_cast<DesignerUi*>(data);
  if (self.menu_open()) return PLAINROOT_UI_RESULT_OK;
  if (self.sheet_ != Sheet::closed && event->type == PLAINROOT_UI_EVENT_KEY_DOWN &&
      event->key == PLAINROOT_UI_KEY_ESCAPE) {
    std::uint32_t open = 0;
    if (plainroot_ui_dropdown_get_open_v1(widget, &open) == PLAINROOT_UI_RESULT_OK && open)
      return PLAINROOT_UI_RESULT_OK;
    self.dismiss_sheet();
    *handled = PLAINROOT_UI_EVENT_HANDLED;
  } else if ((widget == self.sheet_surface_ || widget == self.component_actions_) &&
      (event->type == PLAINROOT_UI_EVENT_POINTER_DOWN || event->type == PLAINROOT_UI_EVENT_POINTER_UP)) {
    // Consume presses on overlay backgrounds so they do not select the preview underneath.
    *handled = PLAINROOT_UI_EVENT_HANDLED;
  }
  return PLAINROOT_UI_RESULT_OK;
}

}  // namespace plainroot::designer
