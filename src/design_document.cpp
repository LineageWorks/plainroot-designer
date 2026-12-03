#include "design_document.hpp"
#include "component_appearance.hpp"
#include "layout_choices.hpp"
#include "picker_properties.hpp"
#include "rich_text_properties.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <ranges>
#include <set>
#include <utility>

namespace plainroot::designer {
namespace {

using Json = nlohmann::ordered_json;
constexpr std::size_t history_limit = 64;
constexpr int schema_version = 2;

constexpr std::array kinds{
    Kind::label, Kind::text_field, Kind::toggle, Kind::button, Kind::markdown,
    Kind::row, Kind::column, Kind::padding, Kind::scroll, Kind::adaptive_grid, Kind::responsive,
    Kind::slider, Kind::number_stepper, Kind::validated_text, Kind::slot, Kind::paragraph, Kind::text_area,
    Kind::dropdown, Kind::checkbox, Kind::card, Kind::callout, Kind::divider, Kind::horizontal_scroll,
    Kind::scroll_area, Kind::grid, Kind::wrap, Kind::adaptive_box, Kind::alignment, Kind::centered_row,
    Kind::overlay, Kind::toolbar, Kind::split_pane, Kind::tabs, Kind::tab_page, Kind::view_switcher,
    Kind::disclosure, Kind::radio_group, Kind::list_box, Kind::button_group,
    Kind::search_field, Kind::password_field, Kind::code_block, Kind::progress_indicator,
    Kind::icon_button, Kind::toggle_icon_button, Kind::fab, Kind::extended_fab, Kind::split_button, Kind::form_field,
    Kind::pagination, Kind::carousel, Kind::assist_chip, Kind::filter_chip, Kind::suggestion_chip, Kind::input_chip,
    Kind::date_picker, Kind::time_picker, Kind::link, Kind::rich_text, Kind::image, Kind::icon,
    Kind::list, Kind::list_item, Kind::table, Kind::repeat, Kind::row_selection, Kind::navigation_drawer,
    Kind::app_bar, Kind::app_bar_action, Kind::menu_button, Kind::menu_item, Kind::menu_separator, Kind::submenu};

bool valid_text(std::string_view value, std::size_t maximum, bool multiline) {
  return value.size() <= maximum && std::ranges::all_of(value, [=](unsigned char byte) {
    return byte >= 0x20 || (multiline && (byte == '\n' || byte == '\t'));
  });
}

unsigned unsigned_value(const Json& value, unsigned minimum, unsigned maximum) {
  if (!value.is_number_integer() || value < minimum || value > maximum)
    throw std::invalid_argument("invalid unsigned value");
  return value.get<unsigned>();
}

std::int32_t option_value(const Json& value) {
  if (value.is_number_integer()) {
    if (value.is_number_unsigned()) {
      const auto number = value.get<std::uint64_t>();
      if (number <= std::numeric_limits<std::int32_t>::max()) return static_cast<std::int32_t>(number);
    } else {
      const auto number = value.get<std::int64_t>();
      if (number >= std::numeric_limits<std::int32_t>::min() &&
          number <= std::numeric_limits<std::int32_t>::max()) return static_cast<std::int32_t>(number);
    }
  }
  throw std::invalid_argument("invalid selection option value");
}

void push_snapshot(std::vector<Document>& snapshots, const Document& document) {
  if (snapshots.size() == history_limit) snapshots.erase(snapshots.begin());
  snapshots.push_back(document);
}

bool applies(const IntegerProperty& property, Kind kind) {
  return (property.kinds & kind_mask(kind)).any();
}

Json encode_properties(const Node& node) {
  if (is_numeric(node.kind))
    return {{"min", node.numeric.minimum}, {"max", node.numeric.maximum}, {"step", node.numeric.step},
            {"initial", node.numeric.initial}, {"key", node.numeric.key}};
  if (node.kind == Kind::validated_text) return {{"required_message", node.required_message}};
  Json properties = Json::object();
  if (node.kind == Kind::slot) {
    if (node.slot_preview != SlotPreview::empty)
      properties["preview"] = slot_preview_tokens[static_cast<std::size_t>(node.slot_preview)];
    if (!node.slot_sample.empty()) properties["preview_text"] = node.slot_sample;
  }
  if (node.kind == Kind::form_field) {
    if (!node.form_description.empty()) properties["description"] = node.form_description;
    if (!node.required_message.empty()) properties["required_message"] = node.required_message;
  }
  if (has_selection_options(node.kind)) {
    auto options = Json::array();
    for (const auto& option : node.selection.options) {
      Json entry{{"value", option.value}, {"label", option.label}};
      if (!option.icon.empty()) entry["icon"] = option.icon;
      if (!option.route.empty()) entry["route"] = option.route;
      options.push_back(std::move(entry));
    }
    properties = {{"initial", node.selection.initial}, {"options", std::move(options)}};
    if (node.selection.compact) properties["compact"] = true;
  }
  if (!node.appearance.empty()) properties[appearance_key(node.kind)] = node.appearance;
  if (!node.icon.empty()) properties["icon"] = node.icon;
  if (node.kind == Kind::image) properties["resource"] = node.image_resource;
  if (node.decorative) properties["decorative"] = true;
  if (node.kind == Kind::table) {
    properties["collection"] = node.table.collection;
    properties["key_type"] = node.table.key_type;
    auto columns = Json::array();
    for (const auto& column : node.table.columns) {
      Json entry{{"field", column.field}, {"header", column.header}, {"width_weight", column.width_weight}};
      if (!column.sample.empty()) entry["sample"] = column.sample;
      columns.push_back(std::move(entry));
    }
    properties["columns"] = std::move(columns);
  }
  if (node.kind == Kind::repeat) {
    properties["collection"] = node.repeat.collection;
    properties["key_type"] = node.repeat.key_type;
  }
  if (!node.model_field.empty()) properties["model_field"] = node.model_field;
  if (!node.secondary_action.empty()) properties["secondary_action"] = node.secondary_action;
  if (node.hide_selection_indicator) properties["show_selection_indicator"] = false;
  if (has_placeholder(node.kind) && !node.placeholder.empty())
    properties["placeholder"] = node.placeholder;
  if (node.initial_page != 0)
    properties[node.kind == Kind::tabs ? "initial_tab" : "initial_page"] = node.initial_page;
  if (!node.page_key.empty()) properties["page_binding"] = node.page_key;
  if (is_paged_widget(node.kind)) {
    properties["previous_label"] = node.previous_label;
    properties["next_label"] = node.next_label;
  }
  if (node.kind == Kind::rich_text) {
    Json spans = Json::array();
    for (const auto& span : node.spans) {
      Json entry{{"id", span.id}, {"text", span.text}};
      if (!span.style.empty()) entry["style"] = span.style;
      if (!span.action.empty()) entry["action"] = span.action;
      spans.push_back(std::move(entry));
    }
    properties["spans"] = std::move(spans);
  }
  if (is_date_time_picker(node.kind)) {
    const auto& picker = node.picker;
    if (!picker.binding.empty()) properties["binding"] = picker.binding;
    for (const auto& property : picker_range_properties)
      if (!(picker.*property.value).empty()) properties[property.key] = picker.*property.value;
    if (node.kind == Kind::date_picker) {
      if (!picker.today.empty()) properties["today"] = picker.today;
      if (!picker.calendar.empty()) properties["calendar"] = picker.calendar;
      if (picker.first_weekday) properties["first_weekday"] = *picker.first_weekday;
    } else {
      if (picker.hour_cycle != 24) properties["hour_cycle"] = picker.hour_cycle;
      if (!picker.mode.empty()) properties["mode"] = picker.mode;
      for (const auto& property : time_picker_labels)
        if (!(picker.*property.value).empty()) properties[property.key] = picker.*property.value;
    }
  }
  if (node.header_action != 0)
    properties[node.kind == Kind::app_bar ? "leading_action" : "header_action"] = node.header_action;
  if (node.disabled) properties["enabled"] = false;
  if (node.expanded) properties["expanded"] = true;
  if (node.indeterminate) properties["indeterminate"] = true;
  if (!node.progress_key.empty()) properties["progress_binding"] = node.progress_key;
  if (!node.tooltip.text.empty()) {
    auto tooltip = Json{{"text", node.tooltip.text}};
    if (!node.tooltip.supporting_text.empty()) tooltip["supporting_text"] = node.tooltip.supporting_text;
    properties["tooltip"] = std::move(tooltip);
  }
  if (!node.badge.description.empty()) {
    auto badge = Json{{"description", node.badge.description}};
    if (!node.badge.label.empty()) badge["label"] = node.badge.label;
    properties["badge"] = std::move(badge);
  }
  for (const auto& property : layout_choices)
    if (property.kind == node.kind && !(node.*property.value).empty())
      properties[property.key] = node.*property.value;
  for (const auto& property : integer_properties)
    if (applies(property, node.kind) && (!property.omit_zero || node.*property.value != 0))
      properties[property.key] = node.*property.value;
  return properties;
}

void decode_properties(Node& node, const Json& properties, std::string_view& field) {
  if (!properties.is_object()) throw std::invalid_argument("invalid component properties");
  if (is_numeric(node.kind)) {
    if (properties.empty()) return;
    constexpr std::array<std::string_view, 5> keys{"min", "max", "step", "initial", "key"};
    for (const auto& [key, value] : properties.items()) {
      if (std::ranges::find(keys, key) != keys.end()) continue;
      field = key;
      throw std::invalid_argument("unknown numeric property");
    }
    const auto number = [&](std::string_view key) {
      field = key;
      return properties.at(key).get<double>();
    };
    node.numeric = {number("min"), number("max"), number("step"), number("initial"), {}};
    field = "key";
    node.numeric.key = properties.at("key").get<std::string>();
    return;
  }
  if (node.kind == Kind::validated_text) {
    for (const auto& [key, value] : properties.items()) {
      if (key == "required_message") continue;
      field = key;
      throw std::invalid_argument("unknown validation property");
    }
    field = "required_message";
    node.required_message = properties.at("required_message").get<std::string>();
    return;
  }
  const bool selection = has_selection_options(node.kind);
  if (selection) {
    field = "initial";
    node.selection.initial = option_value(properties.at("initial"));
    field = "options";
    const auto& options = properties.at("options");
    if (!options.is_array() || options.empty() || options.size() > maximum_selection_options)
      throw std::invalid_argument("invalid selection options");
    for (const auto& option : options) {
      if (!option.is_object() || option.size() != 2U + option.contains("icon") + option.contains("route"))
        throw std::invalid_argument("invalid selection option");
      const auto icon = option.value("icon", std::string{});
      if ((option.contains("icon") && (!supports_option_icons(node.kind) || icon.empty())) ||
          (option.contains("route") != (node.kind == Kind::navigation_drawer)))
        throw std::invalid_argument("invalid selection option keys");
      node.selection.options.push_back({
          option_value(option.at("value")), option.at("label").get<std::string>(), icon,
          option.value("route", std::string{})});
    }
  }
  for (const auto& [key, value] : properties.items()) {
    field = key;
    if (node.kind == Kind::repeat && key == "collection") {
      node.repeat.collection = value.get<std::string>();
      continue;
    }
    if (node.kind == Kind::repeat && key == "key_type") {
      node.repeat.key_type = value.get<std::string>();
      continue;
    }
    if (supports_model_field(node.kind) && key == "model_field") {
      node.model_field = value.get<std::string>();
      continue;
    }
    if (node.kind == Kind::table && key == "collection") {
      node.table.collection = value.get<std::string>();
      continue;
    }
    if (node.kind == Kind::table && key == "key_type") {
      node.table.key_type = value.get<std::string>();
      continue;
    }
    if (node.kind == Kind::table && key == "columns") {
      if (!value.is_array() || value.empty() || value.size() > maximum_table_columns)
        throw std::invalid_argument("invalid table column array");
      for (const auto& column : value) {
        if (!column.is_object() || column.size() != 3U + column.contains("sample"))
          throw std::invalid_argument("invalid table column");
        node.table.columns.push_back({column.at("field").get<std::string>(), column.at("header").get<std::string>(),
            unsigned_value(column.at("width_weight"), 0, 100), column.value("sample", std::string{})});
      }
      continue;
    }
    if (node.kind == Kind::rich_text && key == "spans") {
      if (!value.is_array() || value.empty() || value.size() > maximum_rich_spans)
        throw std::invalid_argument("invalid rich text spans");
      for (const auto& span : value) {
        if (!span.is_object() || span.size() != 2U + span.contains("style") + span.contains("action"))
          throw std::invalid_argument("invalid rich text span");
        node.spans.push_back({span.at("id").get<std::string>(), span.at("text").get<std::string>(),
            span.value("style", std::string{}), span.value("action", std::string{})});
      }
      continue;
    }
    if (is_date_time_picker(node.kind) && key != "flex") {
      auto& picker = node.picker;
      if (key == "first_weekday" && node.kind == Kind::date_picker)
        picker.first_weekday = unsigned_value(value, 0, 6);
      else if (key == "hour_cycle" && node.kind == Kind::time_picker)
        picker.hour_cycle = unsigned_value(value, 12, 24);
      else {
        auto member = key == "binding" ? &PickerProperties::binding : nullptr;
        for (const auto& property : picker_range_properties)
          if (key == property.key) member = property.value;
        if (node.kind == Kind::date_picker) {
          if (key == "today") member = &PickerProperties::today;
          if (key == "calendar") member = &PickerProperties::calendar;
        } else {
          if (key == "mode") member = &PickerProperties::mode;
          for (const auto& property : time_picker_labels)
            if (key == property.key) member = property.value;
        }
        if (!member) throw std::invalid_argument("unknown date/time picker property");
        picker.*member = value.get<std::string>();
      }
      continue;
    }
    if (selection && (key == "initial" || key == "options")) continue;
    if (node.kind == Kind::navigation_drawer && key == "compact") {
      node.selection.compact = value.get<bool>();
      continue;
    }
    if (key == appearance_key(node.kind) && !key.empty()) {
      node.appearance = value.get<std::string>();
      if (!appearance_option(node)) throw std::invalid_argument("unknown component appearance");
      continue;
    }
    if (key == "placeholder" && has_placeholder(node.kind)) {
      node.placeholder = value.get<std::string>();
      continue;
    }
    if (key == "icon" && supports_icon(node.kind)) {
      node.icon = value.get<std::string>();
      if (node.icon.empty()) throw std::invalid_argument("invalid icon name");
      continue;
    }
    if (key == "preview" && node.kind == Kind::slot) {
      const auto& token = value.get_ref<const std::string&>();
      const auto found = std::ranges::find(slot_preview_tokens, token);
      if (found == slot_preview_tokens.end())
        throw std::invalid_argument("unknown slot preview");
      node.slot_preview = static_cast<SlotPreview>(found - slot_preview_tokens.begin());
      continue;
    }
    if (key == "preview_text" && node.kind == Kind::slot) {
      node.slot_sample = value.get<std::string>();
      continue;
    }
    if (key == "resource" && node.kind == Kind::image) {
      node.image_resource = value.get<std::string>();
      continue;
    }
    if (key == "decorative" && is_media(node.kind)) {
      node.decorative = value.get<bool>();
      continue;
    }
    if (node.kind == Kind::form_field && key == "description") {
      node.form_description = value.get<std::string>();
      continue;
    }
    if (node.kind == Kind::form_field && key == "required_message") {
      node.required_message = value.get<std::string>();
      continue;
    }
    if (key == "show_selection_indicator" && node.kind == Kind::filter_chip) {
      node.hide_selection_indicator = !value.get<bool>();
      continue;
    }
    if (key == "secondary_action" && node.kind == Kind::split_button) {
      node.secondary_action = value.get<std::string>();
      continue;
    }
    if (key == "tooltip" && supports_tooltip(node.kind)) {
      node.tooltip.text = value.at("text").get<std::string>();
      node.tooltip.supporting_text = value.value("supporting_text", std::string{});
      if (node.tooltip.text.empty() || value.size() != 1U + value.contains("supporting_text"))
        throw std::invalid_argument("invalid tooltip properties");
      continue;
    }
    if (key == "badge" && supports_badge(node.kind)) {
      node.badge.description = value.at("description").get<std::string>();
      node.badge.label = value.value("label", std::string{});
      if (node.badge.description.empty() || value.size() != 1U + value.contains("label"))
        throw std::invalid_argument("invalid badge properties");
      continue;
    }
    if ((key == "initial_tab" && node.kind == Kind::tabs) ||
        (key == "initial_page" && (node.kind == Kind::view_switcher || node.kind == Kind::carousel))) {
      node.initial_page = static_cast<NodeId>(unsigned_value(value, 0, std::numeric_limits<NodeId>::max()));
      continue;
    }
    if (is_paged_widget(node.kind) && key == "previous_label") {
      node.previous_label = value.get<std::string>();
      continue;
    }
    if (is_paged_widget(node.kind) && key == "next_label") {
      node.next_label = value.get<std::string>();
      continue;
    }
    if (key == "page_binding" && has_page_binding(node.kind)) {
      node.page_key = value.get<std::string>();
      continue;
    }
    if ((node.kind == Kind::disclosure && key == "header_action") ||
        (node.kind == Kind::app_bar && key == "leading_action")) {
      node.header_action = static_cast<NodeId>(unsigned_value(value, 0, std::numeric_limits<NodeId>::max()));
      continue;
    }
    if (key == "enabled" && (is_bar_action(node.kind) || node.kind == Kind::menu_item || node.kind == Kind::submenu)) {
      node.disabled = !value.get<bool>();
      continue;
    }
    if (node.kind == Kind::disclosure && key == "expanded") {
      node.expanded = value.get<bool>();
      continue;
    }
    if (node.kind == Kind::progress_indicator && key == "indeterminate") {
      node.indeterminate = value.get<bool>();
      continue;
    }
    if (node.kind == Kind::progress_indicator && key == "progress_binding") {
      node.progress_key = value.get<std::string>();
      continue;
    }
    const auto choice = std::ranges::find_if(layout_choices, [&](const auto& property) {
      return property.kind == node.kind && property.key == key;
    });
    if (choice != layout_choices.end()) {
      if (!choice->set_token(node, value.get<std::string>()))
        throw std::invalid_argument("unknown layout property value");
      continue;
    }
    const auto property = std::ranges::find_if(integer_properties, [&](const auto& candidate) {
      return candidate.key == key && applies(candidate, node.kind);
    });
    if (property == integer_properties.end())
      throw std::invalid_argument("unknown component property");
    node.*property->value = unsigned_value(value, property->minimum, property->maximum);
  }
}

}  // namespace

std::string_view kind_name(Kind kind) {
  switch (kind) {
    case Kind::label: return "label";
    case Kind::text_field: return "text_field";
    case Kind::search_field: return "search_field";
    case Kind::password_field: return "password_field";
    case Kind::toggle: return "switch";
    case Kind::button: return "button";
    case Kind::icon_button: return "icon_button";
    case Kind::toggle_icon_button: return "toggle_icon_button";
    case Kind::fab: return "fab";
    case Kind::extended_fab: return "extended_fab";
    case Kind::split_button: return "split_button";
    case Kind::markdown: return "markdown";
    case Kind::row: return "row";
    case Kind::column: return "column";
    case Kind::padding: return "padding";
    case Kind::scroll: return "scroll";
    case Kind::horizontal_scroll: return "horizontal_scroll";
    case Kind::scroll_area: return "scroll_area";
    case Kind::adaptive_grid: return "adaptive_grid";
    case Kind::grid: return "grid";
    case Kind::wrap: return "wrap";
    case Kind::adaptive_box: return "adaptive_box";
    case Kind::alignment: return "alignment";
    case Kind::centered_row: return "centered_row";
    case Kind::overlay: return "overlay";
    case Kind::toolbar: return "toolbar";
    case Kind::split_pane: return "split_pane";
    case Kind::tabs: return "tabs";
    case Kind::tab_page: return "tab";
    case Kind::view_switcher: return "view_switcher";
    case Kind::pagination: return "pagination";
    case Kind::carousel: return "carousel";
    case Kind::date_picker: return "date_picker";
    case Kind::time_picker: return "time_picker";
    case Kind::assist_chip: return "assist_chip";
    case Kind::filter_chip: return "filter_chip";
    case Kind::suggestion_chip: return "suggestion_chip";
    case Kind::input_chip: return "input_chip";
    case Kind::disclosure: return "disclosure";
    case Kind::responsive: return "responsive_view";
    case Kind::slider: return "slider";
    case Kind::number_stepper: return "number_stepper";
    case Kind::validated_text: return "validated_text";
    case Kind::form_field: return "form_field";
    case Kind::slot: return "slot";
    case Kind::paragraph: return "paragraph";
    case Kind::link: return "link";
    case Kind::rich_text: return "rich_text";
    case Kind::image: return "image";
    case Kind::icon: return "icon";
    case Kind::list: return "list";
    case Kind::list_item: return "list_item";
    case Kind::table: return "table";
    case Kind::repeat: return "repeat";
    case Kind::row_selection: return "row_selection";
    case Kind::navigation_drawer: return "navigation_drawer";
    case Kind::app_bar: return "app_bar";
    case Kind::app_bar_action: return "app_bar_action";
    case Kind::menu_button: return "menu_button";
    case Kind::menu_item: return "menu_item";
    case Kind::menu_separator: return "menu_separator";
    case Kind::submenu: return "submenu";
    case Kind::code_block: return "code_block";
    case Kind::progress_indicator: return "progress_indicator";
    case Kind::text_area: return "text_area";
    case Kind::dropdown: return "dropdown";
    case Kind::radio_group: return "radio_group";
    case Kind::list_box: return "list_box";
    case Kind::button_group: return "button_group";
    case Kind::checkbox: return "checkbox";
    case Kind::card: return "card";
    case Kind::callout: return "callout";
    case Kind::divider: return "divider";
  }
  return {};
}

bool integer_property_applies(const IntegerProperty& property, Kind kind) {
  return !kind_name(kind).empty() && applies(property, kind);
}

std::size_t child_limit(Kind kind) {
  switch (kind) {
    case Kind::row:
    case Kind::column:
    case Kind::card:
    case Kind::callout:
    case Kind::grid:
    case Kind::wrap:
    case Kind::adaptive_box:
    case Kind::overlay:
    case Kind::toolbar:
    case Kind::tabs:
    case Kind::view_switcher:
    case Kind::carousel:
    case Kind::disclosure:
    case Kind::list:
    case Kind::list_item:
    case Kind::menu_button:
    case Kind::submenu:
    case Kind::adaptive_grid: return maximum_nodes;
    case Kind::app_bar:
    case Kind::centered_row: return 3;
    case Kind::padding:
    case Kind::alignment:
    case Kind::scroll:
    case Kind::horizontal_scroll:
    case Kind::tab_page:
    case Kind::repeat:
    case Kind::scroll_area:
    case Kind::form_field: return 1;
    case Kind::responsive:
    case Kind::split_pane: return 2;
    default: return 0;
  }
}

bool is_layout(Kind kind) { return child_limit(kind) != 0; }

bool accepts_child(Kind parent, Kind child) {
  if (parent == Kind::app_bar) return is_bar_action(child);
  if (is_menu_container(parent) || is_menu_entry(child))
    return is_menu_container(parent) && is_menu_entry(child);
  if (child == Kind::app_bar_action) return false;
  if (parent == Kind::form_field) return child == Kind::text_field || child == Kind::text_area;
  if (parent == Kind::list || child == Kind::list_item)
    return parent == Kind::list && child == Kind::list_item;
  return is_layout(parent) && (parent == Kind::tabs) == (child == Kind::tab_page);
}

bool has_authored_pages(Kind kind) {
  return kind == Kind::tabs || kind == Kind::view_switcher || kind == Kind::carousel;
}

bool is_paged_widget(Kind kind) { return kind == Kind::pagination || kind == Kind::carousel; }

bool has_page_binding(Kind kind) { return kind == Kind::view_switcher || is_paged_widget(kind); }

std::size_t initial_page_index(const Document& document, const Node& layout) {
  if (!layout.initial_page) return 0;
  const auto children = children_of(document, layout.id);
  const auto found = std::ranges::find(children, layout.initial_page, &Node::id);
  return found == children.end() ? 0 : static_cast<std::size_t>(found - children.begin());
}

std::string page_binding(const Node& node) {
  return node.page_key.empty() ? "page_" + std::to_string(node.id) : node.page_key;
}

std::string progress_binding(const Node& node) {
  return node.progress_key.empty() ? "progress_" + std::to_string(node.id) : node.progress_key;
}

std::string picker_binding(const Node& node) {
  return node.picker.binding.empty() ? "picker_" + std::to_string(node.id) : node.picker.binding;
}

bool is_scroll_area(Kind kind) {
  return kind == Kind::scroll || kind == Kind::horizontal_scroll || kind == Kind::scroll_area;
}

bool has_layout_name(Kind kind) {
  return kind == Kind::horizontal_scroll || kind == Kind::scroll_area || kind == Kind::toolbar ||
      kind == Kind::split_pane || kind == Kind::tabs || kind == Kind::tab_page || kind == Kind::view_switcher ||
      kind == Kind::disclosure || kind == Kind::form_field || kind == Kind::carousel ||
      kind == Kind::list || kind == Kind::list_item;
}

bool is_numeric(Kind kind) { return kind == Kind::slider || kind == Kind::number_stepper; }

bool is_boolean(Kind kind) {
  return kind == Kind::toggle || kind == Kind::checkbox || kind == Kind::row_selection ||
      kind == Kind::toggle_icon_button || kind == Kind::filter_chip;
}

bool is_chip(Kind kind) {
  return kind == Kind::assist_chip || kind == Kind::filter_chip ||
      kind == Kind::suggestion_chip || kind == Kind::input_chip;
}

bool is_action_button(Kind kind) {
  return kind == Kind::button || kind == Kind::icon_button || kind == Kind::fab ||
      kind == Kind::extended_fab || kind == Kind::split_button ||
      (is_chip(kind) && kind != Kind::filter_chip);
}

bool has_primary_action(Kind kind) {
  return is_action_button(kind) || kind == Kind::link || kind == Kind::row_selection ||
      kind == Kind::app_bar_action || kind == Kind::menu_item;
}

bool supports_icon(Kind kind) {
  return is_bar_action(kind) || kind == Kind::icon || kind == Kind::icon_button || kind == Kind::toggle_icon_button ||
      kind == Kind::fab || kind == Kind::extended_fab;
}

bool supports_disabled(const Document& document, const Node& node) {
  const auto* parent = find_node(document, node.parent);
  return node.kind == Kind::app_bar_action || node.kind == Kind::menu_item || node.kind == Kind::submenu ||
      (node.kind == Kind::menu_button && parent && parent->kind == Kind::app_bar);
}

bool menu_has_commands(const Document& document, NodeId menu) {
  return std::ranges::any_of(children_of(document, menu), [&](const Node* child) {
    return !child->disabled && (child->kind == Kind::menu_item ||
        (child->kind == Kind::submenu && menu_has_commands(document, child->id)));
  });
}

std::size_t menu_level(const Document& document, const Node& node) {
  auto level = std::size_t{1};
  const auto* parent = find_node(document, node.parent);
  while (parent && is_menu_container(parent->kind) && level <= maximum_menu_levels) {
    ++level;
    parent = find_node(document, parent->parent);
  }
  return level;
}

bool supports_tooltip(Kind kind) { return is_action_button(kind) || is_boolean(kind); }

bool supports_badge(Kind kind) {
  return is_action_button(kind) || kind == Kind::toggle_icon_button || kind == Kind::filter_chip;
}

bool valid_tooltip(const TooltipProperties& tooltip) {
  if (tooltip.text.empty()) return tooltip.supporting_text.empty();
  return tooltip.text.find_first_not_of(' ') != std::string::npos &&
      valid_label(tooltip.text) && valid_paragraph_text(tooltip.text) &&
      (tooltip.supporting_text.empty() || (tooltip.supporting_text.size() <= maximum_tooltip_support_bytes &&
                                         tooltip.supporting_text.find_first_not_of(" \n") != std::string::npos &&
                                         valid_paragraph_text(tooltip.supporting_text)));
}

bool valid_badge(const BadgeProperties& badge) {
  if (badge.description.empty()) return badge.label.empty();
  return badge.description.find_first_not_of(' ') != std::string::npos &&
      valid_label(badge.description) && valid_paragraph_text(badge.description) &&
      (badge.label.empty() || (badge.label.size() <= maximum_badge_label_bytes && valid_label(badge.label) &&
                              badge.label.find_first_not_of(' ') != std::string::npos &&
                              valid_paragraph_text(badge.label)));
}

bool is_field_variant(Kind kind) { return kind == Kind::search_field || kind == Kind::password_field; }

bool has_placeholder(Kind kind) { return kind == Kind::text_area || is_field_variant(kind); }

bool has_selection_options(Kind kind) {
  return !selection_option_name(kind).empty();
}

std::string_view selection_option_name(Kind kind) {
  switch (kind) {
    case Kind::dropdown:
    case Kind::list_box: return "list_box_option";
    case Kind::radio_group: return "radio_button";
    case Kind::button_group: return "button_group_option";
    case Kind::navigation_drawer: return "navigation_drawer_item";
    default: return {};
  }
}

bool supports_option_icons(Kind kind) {
  return kind == Kind::button_group || kind == Kind::navigation_drawer;
}

bool valid_project_id(std::string_view value) {
  if (value.empty() || value.size() > maximum_project_id_bytes ||
      (value.front() >= '0' && value.front() <= '9')) return false;
  return std::ranges::all_of(value, [](char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_';
  });
}

bool valid_selection(Kind kind, const SelectionProperties& selection) {
  const bool drawer = kind == Kind::navigation_drawer;
  if (selection.options.empty() || selection.options.size() > maximum_selection_options ||
      (!drawer && selection.compact)) return false;
  std::set<std::int32_t> values;
  std::set<std::string_view> routes;
  for (const auto& option : selection.options)
    if (!valid_label(option.label) || !values.insert(option.value).second ||
        (!option.icon.empty() && (!supports_option_icons(kind) || bundled_icon_id(option.icon) == 0)) ||
        (drawer ? !valid_project_id(option.route) || !routes.insert(option.route).second : !option.route.empty()))
      return false;
  return values.contains(selection.initial);
}

bool valid_numeric(const NumericProperties& range) {
  const auto width = range.maximum - range.minimum;
  const auto steps = (range.initial - range.minimum) / range.step;
  return std::isfinite(range.minimum) && std::isfinite(range.maximum) &&
      std::isfinite(range.initial) && std::isfinite(range.step) && range.step > 0 &&
      std::isfinite(width) && width > 0 && range.step <= width && range.initial >= range.minimum &&
      range.initial <= range.maximum && std::isfinite(steps) &&
      std::abs(steps - std::round(steps)) <= 1e-8;
}

bool valid_numeric_key(std::string_view key) {
  if (key.empty()) return true;
  if (key.size() > maximum_action_bytes - std::string_view("number_").size() ||
      (key.front() >= '0' && key.front() <= '9')) return false;
  return std::ranges::all_of(key, [](unsigned char byte) {
    return (byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z') ||
           (byte >= '0' && byte <= '9') || byte == '_';
  });
}

std::string numeric_binding(const Node& node) {
  return "number_" + (node.numeric.key.empty() ? std::to_string(node.id) : node.numeric.key);
}

const Node* find_node(const Document& document, NodeId id) {
  const auto found = std::ranges::find(document.nodes, id, &Node::id);
  return found == document.nodes.end() ? nullptr : &*found;
}

const Node* containing_repeat(const Document& document, const Node& node) {
  auto parent = node.parent;
  for (std::size_t depth = 0; depth < maximum_layout_depth && parent != 0; ++depth) {
    const auto* ancestor = find_node(document, parent);
    if (!ancestor || ancestor->kind == Kind::repeat) return ancestor;
    parent = ancestor->parent;
  }
  return nullptr;
}

bool supports_model_field(Kind kind) {
  return kind == Kind::label || kind == Kind::button || kind == Kind::row_selection;
}

bool supports_repeat_content(Kind kind) {
  return supports_model_field(kind) || kind == Kind::row || kind == Kind::column || kind == Kind::wrap ||
      kind == Kind::card || kind == Kind::padding || kind == Kind::alignment || kind == Kind::adaptive_box;
}

std::optional<CollectionFields> repeat_fields(const Document& document, NodeId repeat_id) {
  CollectionFields fields;
  for (const auto& node : document.nodes) {
    if (node.model_field.empty()) continue;
    const auto* scope = containing_repeat(document, node);
    if (!scope || scope->id != repeat_id) continue;
    const std::string_view type = node.kind == Kind::row_selection ? "bool" : "text";
    const auto [field, inserted] = fields.try_emplace(node.model_field, type);
    if (!inserted && field->second != type) return std::nullopt;
  }
  return fields;
}

std::vector<const Node*> children_of(const Document& document, NodeId parent) {
  std::vector<const Node*> children;
  for (const auto& node : document.nodes)
    if (node.parent == parent) children.push_back(&node);
  return children;
}

std::string binding_id(NodeId id) { return "value_" + std::to_string(id); }

std::string slot_id(NodeId id) { return "markdown_" + std::to_string(id); }

bool valid_label(std::string_view label) {
  return !label.empty() && valid_text(label, maximum_label_bytes, false);
}

bool valid_table(const TableProperties& table) {
  if (table.collection.empty() || !valid_numeric_key(table.collection) ||
      table.columns.empty() || table.columns.size() > maximum_table_columns ||
      std::ranges::find(table_key_types, table.key_type) == table_key_types.end())
    return false;
  std::set<std::string_view> fields;
  unsigned total_weight = 0;
  for (const auto& column : table.columns) {
    if (column.field.empty() || !valid_numeric_key(column.field) || !fields.insert(column.field).second ||
        !valid_label(column.header) || column.width_weight > 100 ||
        (!column.sample.empty() && !valid_label(column.sample)))
      return false;
    total_weight += column.width_weight;
  }
  return total_weight != 0;
}

bool valid_form_description(std::string_view text) {
  return text.empty() || (text.size() <= maximum_form_description_bytes && valid_paragraph_text(text));
}

bool valid_paragraph_text(std::string_view text) {
  if (text.empty() || !valid_text(text, maximum_value_bytes, true) ||
      text.contains('\t') || text.contains('\x7f') ||
      text.contains("\xe2\x80\xa8") || text.contains("\xe2\x80\xa9")) return false;
  // The renderer accepts LF as a line break and rejects control characters.
  for (size_t offset = text.find('\xc2'); offset != text.npos && offset + 1 < text.size();
       offset = text.find('\xc2', offset + 1)) {
    const auto byte = static_cast<unsigned char>(text[offset + 1]);
    if (byte >= 0x80 && byte <= 0x9f) return false;
  }
  return true;
}

bool valid_action_id(std::string_view action) {
  if (action.empty() || action.size() > maximum_action_bytes) return false;
  return std::ranges::all_of(action, [](unsigned char byte) {
    return (byte >= 'a' && byte <= 'z') || (byte >= '0' && byte <= '9') ||
           byte == '.' || byte == '_' || byte == '-';
  });
}

bool valid_document(const Document& document) {
  if (document.next_id <= 0 || document.nodes.size() > maximum_nodes || document.root_spacing > 256)
    return false;
  std::set<NodeId> seen;
  std::set<std::string> slots;
  std::set<std::string> page_keys;
  std::set<std::string> progress_keys;
  std::set<std::string> picker_keys;
  std::map<std::string_view, std::string_view> action_keys;
  for (const auto& node : document.nodes) {
    const auto* repeat = containing_repeat(document, node);
    if (repeat && !supports_repeat_content(node.kind)) return false;
    if ((!node.model_field.empty() && (!repeat || !supports_model_field(node.kind) || !valid_numeric_key(node.model_field))) ||
        (node.kind == Kind::row_selection && node.model_field.empty())) return false;
    if (node.kind == Kind::repeat) {
      if (node.repeat.collection.empty() || !valid_numeric_key(node.repeat.collection) ||
          std::ranges::find(table_key_types, node.repeat.key_type) == table_key_types.end() ||
          !repeat_fields(document, node.id)) return false;
    } else if (node.repeat != RepeatProperties{}) return false;
    const bool multiline = node.kind == Kind::markdown || node.kind == Kind::paragraph ||
        node.kind == Kind::text_area || node.kind == Kind::code_block;
    if (node.id <= 0 || node.id >= document.next_id || !seen.insert(node.id).second ||
        kind_name(node.kind).empty() || !valid_label(node.label) ||
        !valid_text(node.value, maximum_value_bytes, multiline))
      return false;
    if ((has_primary_action(node.kind) && !valid_action_id(node.action)) ||
        (!node.action.empty() && !has_primary_action(node.kind) &&
         (!is_field_variant(node.kind) || !valid_action_id(node.action))) ||
        (node.checked && !is_boolean(node.kind)) ||
        (!node.value.empty() && node.kind != Kind::text_field && node.kind != Kind::validated_text &&
         node.kind != Kind::search_field && !is_date_time_picker(node.kind) &&
         !multiline && node.kind != Kind::slot))
      return false;
    if (has_primary_action(node.kind)) {
      const std::string_view type = repeat ? std::string_view(repeat->repeat.key_type) : std::string_view{};
      const auto [action, inserted] = action_keys.try_emplace(node.action, type);
      if (!inserted && action->second != type) return false;
    }
    if ((node.kind == Kind::paragraph || node.kind == Kind::code_block) &&
        !valid_paragraph_text(node.value)) return false;
    if (node.kind == Kind::rich_text ? !valid_rich_spans(node.spans) : !node.spans.empty())
      return false;
    if (node.kind == Kind::table ? !valid_table(node.table) : node.table != TableProperties{})
      return false;
    if ((node.decorative && !is_media(node.kind)) ||
        (node.kind == Kind::image ? node.image_resource.empty() || !valid_numeric_key(node.image_resource)
                                  : !node.image_resource.empty())) return false;
    if (has_placeholder(node.kind) && node.value.size() > node.max_bytes) return false;
    if (!node.placeholder.empty() && (!has_placeholder(node.kind) || !valid_label(node.placeholder)))
      return false;
    if (node.kind == Kind::slot) {
      if (node.value.empty() || !valid_numeric_key(node.value) || !slots.insert(node.value).second ||
          static_cast<std::size_t>(node.slot_preview) >= slot_preview_tokens.size() ||
          (!node.slot_sample.empty() &&
           (node.slot_preview != SlotPreview::editor || !valid_paragraph_text(node.slot_sample)))) return false;
    } else if (node.slot_preview != SlotPreview::empty || !node.slot_sample.empty()) return false;
    if (node.kind == Kind::markdown && !slots.insert(slot_id(node.id)).second) return false;
    if ((node.kind == Kind::validated_text || !node.required_message.empty()) &&
        ((node.kind != Kind::validated_text && node.kind != Kind::form_field) ||
         !valid_label(node.required_message))) return false;
    if (!node.form_description.empty() &&
        (node.kind != Kind::form_field || !valid_form_description(node.form_description))) return false;
    if (has_selection_options(node.kind) ? !valid_selection(node.kind, node.selection)
                                    : node.selection != SelectionProperties{}) return false;
    if (node.kind == Kind::split_button
            ? !valid_action_id(node.secondary_action) || node.secondary_action == node.action
            : !node.secondary_action.empty()) return false;
    if (node.hide_selection_indicator && node.kind != Kind::filter_chip) return false;
    if (!node.appearance.empty() && !appearance_option(node)) return false;
    const auto* container = find_node(document, node.parent);
    const bool menu_in_bar = node.kind == Kind::menu_button && container && container->kind == Kind::app_bar;
    const bool needs_icon = supports_icon(node.kind) && node.kind != Kind::extended_fab &&
        (node.kind != Kind::menu_button || menu_in_bar);
    if ((!node.icon.empty() && (!supports_icon(node.kind) || bundled_icon_id(node.icon) == 0)) ||
        (node.icon.empty() && needs_icon) || (menu_in_bar && node.flex != 0) ||
        (node.disabled && !supports_disabled(document, node)) ||
        (node.kind == Kind::submenu && menu_level(document, node) > maximum_menu_levels)) return false;
    if (supports_tooltip(node.kind) ? !valid_tooltip(node.tooltip) : node.tooltip != TooltipProperties{}) return false;
    if (supports_badge(node.kind) ? !valid_badge(node.badge) : node.badge != BadgeProperties{}) return false;
    for (const auto& property : layout_choices) {
      if ((node.*property.value).empty()) continue;
      if (property.kind != node.kind || !property.selected(node)) return false;
    }
    if ((node.content_width == 0) != (node.content_height == 0)) return false;
    if (node.initial_page != 0) {
      const auto* initial = find_node(document, node.initial_page);
      if (!has_authored_pages(node.kind) || !initial || initial->parent != node.id) return false;
    }
    if (node.header_action != 0) {
      const auto* action = find_node(document, node.header_action);
      if (!action || action->parent != node.id ||
          !(node.kind == Kind::disclosure ? action->kind == Kind::button
            : node.kind == Kind::app_bar && is_bar_action(action->kind))) return false;
    }
    if (node.expanded && node.kind != Kind::disclosure) return false;
    if (node.kind == Kind::progress_indicator) {
      if (!valid_numeric_key(node.progress_key) || !progress_keys.insert(progress_binding(node)).second) return false;
    } else if (node.indeterminate || !node.progress_key.empty()) return false;
    if (is_paged_widget(node.kind) ? !valid_label(node.previous_label) || !valid_label(node.next_label)
                                  : !node.previous_label.empty() || !node.next_label.empty()) return false;
    if (is_date_time_picker(node.kind)
            ? !valid_picker(node) || !picker_keys.insert(picker_binding(node)).second
            : node.picker != PickerProperties{}) return false;
    if (node.kind == Kind::pagination && node.page_index != 0 && node.page_index >= node.page_count) return false;
    if (has_page_binding(node.kind)) {
      if (!valid_numeric_key(node.page_key) || !page_keys.insert(page_binding(node)).second) return false;
    } else if (!node.page_key.empty()) return false;
    if (is_numeric(node.kind)) {
      if (!valid_numeric(node.numeric) || !valid_numeric_key(node.numeric.key)) return false;
      if (!node.numeric.key.empty() && std::ranges::any_of(document.nodes, [&](const Node& peer) {
            return is_numeric(peer.kind) && peer.numeric.key == node.numeric.key && peer.numeric != node.numeric;
          })) return false;
    } else if (node.numeric != NumericProperties{}) {
      return false;
    }
    for (const auto& property : integer_properties) {
      const auto value = node.*property.value;
      if (applies(property, node.kind) ? value < property.minimum || value > property.maximum
                                       : value != Node{}.*property.value)
        return false;
    }
    if ((node.parent && !container) ||
        !accepts_child(container ? container->kind : Kind::column, node.kind))
      return false;
    NodeId parent = node.parent;
    for (std::size_t depth = 1; parent != 0; ++depth) {
      const auto* ancestor = find_node(document, parent);
      if (depth >= maximum_layout_depth || !ancestor || !is_layout(ancestor->kind)) return false;
      parent = ancestor->parent;
    }
    const auto child_count = children_of(document, node.id).size();
    if (child_count > child_limit(node.kind) || (node.kind == Kind::form_field && child_count != 1) ||
        (node.kind == Kind::app_bar && node.header_action == 0 && child_count > 2)) return false;
  }
  return true;
}

std::optional<Document> decode_document(std::string_view bytes, DesignReadIssue* issue) {
  if (issue) *issue = {};
  if (bytes.empty() || bytes.size() > maximum_document_bytes) return std::nullopt;
  try {
    const auto root = Json::parse(bytes, [](int depth, Json::parse_event_t, Json&) {
      if (depth > 6) throw std::invalid_argument("unexpected design nesting");
      return true;
    });
    if (!root.is_object() || !root.at("version").is_number_integer()) return std::nullopt;
    const bool legacy = root.at("version") == 1;
    if (root.size() != (legacy ? 3 : 4) || (!legacy && root.at("version") != schema_version))
      return std::nullopt;
    const auto& nodes = root.at("nodes");
    if (!nodes.is_array() || nodes.size() > maximum_nodes) return std::nullopt;

    Document document;
    constexpr auto maximum_id = std::numeric_limits<NodeId>::max();
    document.next_id = static_cast<NodeId>(unsigned_value(root.at("next_id"), 1, maximum_id));
    if (!legacy) {
      const auto& layout = root.at("root");
      if (!layout.is_object() || layout.size() != 2 || layout.at("kind") != "column")
        return std::nullopt;
      document.root_spacing = unsigned_value(layout.at("spacing"), 0, 256);
    }
    for (const auto& item : nodes) {
      if (!item.is_object() || item.size() != (legacy ? 6 : 8)) return std::nullopt;
      const auto id = static_cast<NodeId>(unsigned_value(item.at("id"), 1, maximum_id));
      std::string_view field = "kind";
      try {
        const auto& name = item.at("kind").get_ref<const std::string&>();
        const auto kind = std::ranges::find(kinds, name, kind_name);
        if (kind == kinds.end() || (legacy && kind > kinds.begin() + 4)) {
          if (issue) *issue = {id, {}, name, {}};
          return std::nullopt;
        }
        field = "label";
        auto label = item.at("label").get<std::string>();
        field = "value";
        auto value = item.at("value").get<std::string>();
        field = "action";
        auto action = item.at("action").get<std::string>();
        field = "checked";
        Node node{id, *kind, std::move(label), std::move(value), std::move(action), item.at("checked").get<bool>()};
        if (!legacy) {
          field = "parent";
          node.parent = static_cast<NodeId>(unsigned_value(item.at("parent"), 0, maximum_id));
          field = "properties";
          decode_properties(node, item.at("properties"), field);
        }
        document.nodes.push_back(std::move(node));
        continue;
      } catch (const Json::exception&) {
      } catch (const std::invalid_argument&) {
      }
      if (issue) *issue = {id, std::string(field), std::nullopt, {}};
      return std::nullopt;
    }
    if (valid_document(document)) return document;
  } catch (const Json::exception&) {
  } catch (const std::invalid_argument&) {
  }
  return std::nullopt;
}

std::optional<std::string> encode_document(const Document& document) {
  if (!valid_document(document)) return std::nullopt;
  Json nodes = Json::array();
  for (const auto& node : document.nodes) {
    nodes.push_back({{"id", node.id}, {"kind", kind_name(node.kind)}, {"label", node.label},
                     {"value", node.value}, {"action", node.action}, {"checked", node.checked},
                     {"parent", node.parent}, {"properties", encode_properties(node)}});
  }
  try {
    const auto json = Json{{"version", schema_version}, {"next_id", document.next_id},
                      {"root", {{"kind", "column"}, {"spacing", document.root_spacing}}},
                      {"nodes", std::move(nodes)}};
    auto bytes = json.dump(2) + '\n';
    if (bytes.size() > maximum_document_bytes) {
      bytes = json.dump();
      if (bytes.size() < maximum_document_bytes) bytes += '\n';
    }
    if (bytes.size() <= maximum_document_bytes) return bytes;
  } catch (const Json::type_error&) {
  }
  return std::nullopt;
}

bool rename_node(Document& document, NodeId id, std::string_view label) {
  const auto node = std::ranges::find(document.nodes, id, &Node::id);
  if (node == document.nodes.end() || !valid_label(label)) return false;
  node->label = label;
  return true;
}

bool move_node(Document& document, NodeId id, NodeId parent, NodeId before) {
  const auto* source = find_node(document, id);
  const auto* target = find_node(document, before);
  if (!source || (before && (!target || target->parent != parent || before == id))) return false;
  const auto siblings = children_of(document, source->parent);
  const auto next = std::ranges::find(siblings, source) + 1;
  if (parent == source->parent && before == (next == siblings.end() ? 0 : (*next)->id)) return false;
  auto candidate = document;
  if (parent != source->parent) {
    const auto former = std::ranges::find(candidate.nodes, source->parent, &Node::id);
    if (former != candidate.nodes.end()) {
      if (former->initial_page == id) former->initial_page = 0;
      if (former->header_action == id) former->header_action = 0;
    }
  }
  auto moved = *source;
  moved.parent = parent;
  std::erase_if(candidate.nodes, [id](const Node& node) { return node.id == id; });
  const auto position = std::ranges::find(candidate.nodes, before, &Node::id);
  candidate.nodes.insert(position, std::move(moved));
  if (!valid_document(candidate)) return false;
  document = std::move(candidate);
  return true;
}

std::map<NodeId, NodeId> duplicate_subtree(Document& document, NodeId id) {
  const auto* root = find_node(document, id);
  if (!root) return {};
  std::vector<const Node*> subtree{root};
  for (std::size_t index = 0; index < subtree.size(); ++index) {
    const auto children = children_of(document, subtree[index]->id);
    subtree.insert(subtree.end(), children.begin(), children.end());
  }
  if (document.nodes.size() + subtree.size() > maximum_nodes) return {};

  auto candidate = document;
  std::map<NodeId, NodeId> ids;
  for (const auto* source : subtree) {
    while (source->kind == Kind::markdown &&
           std::ranges::any_of(document.nodes, [&](const Node& node) {
             return node.kind == Kind::slot && node.value == slot_id(candidate.next_id);
           })) {
      if (candidate.next_id == std::numeric_limits<NodeId>::max()) return {};
      ++candidate.next_id;
    }
    if (candidate.next_id == std::numeric_limits<NodeId>::max()) return {};
    ids.emplace(source->id, candidate.next_id++);
  }

  const auto unique_binding = [&](const Node& copy, std::string_view prefix, const auto& in_use) {
    const auto base = std::string(prefix) + std::to_string(copy.id);
    auto key = base;
    for (unsigned suffix = 2; std::ranges::any_of(candidate.nodes, [&](const Node& peer) {
           return in_use(peer, key);
         }); ++suffix)
      key = base + '_' + std::to_string(suffix);
    return key;
  };

  auto insert = std::ranges::find(candidate.nodes, id, &Node::id) + 1;
  for (const auto* source : subtree) {
    auto copy = *source;
    copy.id = ids.at(source->id);
    if (source != root) copy.parent = ids.at(source->parent);
    if (copy.initial_page) copy.initial_page = ids.at(copy.initial_page);
    if (copy.header_action) copy.header_action = ids.at(copy.header_action);

    if (copy.kind == Kind::slot)
      copy.value = unique_binding(copy, "slot_copy_", [](const Node& peer, std::string_view key) {
        return peer.kind == Kind::slot && peer.value == key;
      });
    if (has_page_binding(copy.kind))
      copy.page_key = unique_binding(copy, "page_copy_", [](const Node& peer, std::string_view key) {
        return has_page_binding(peer.kind) && page_binding(peer) == key;
      });
    if (copy.kind == Kind::progress_indicator)
      copy.progress_key = unique_binding(copy, "progress_copy_", [](const Node& peer, std::string_view key) {
        return peer.kind == Kind::progress_indicator && progress_binding(peer) == key;
      });
    if (is_date_time_picker(copy.kind))
      copy.picker.binding = unique_binding(copy, "picker_copy_", [](const Node& peer, std::string_view key) {
        return is_date_time_picker(peer.kind) && picker_binding(peer) == key;
      });
    insert = candidate.nodes.insert(insert, std::move(copy)) + 1;
  }
  if (!valid_document(candidate)) return {};
  document = std::move(candidate);
  return ids;
}

std::optional<NodeId> wrap_in_column(Document& document, NodeId id, std::string label) {
  if (document.nodes.size() >= maximum_nodes || document.next_id == std::numeric_limits<NodeId>::max())
    return std::nullopt;
  auto candidate = document;
  const auto child = std::ranges::find(candidate.nodes, id, &Node::id);
  if (child == candidate.nodes.end()) return std::nullopt;
  const auto wrapper_id = candidate.next_id++;
  Node wrapper{wrapper_id, Kind::column, std::move(label), {}, {}, false, child->parent};
  wrapper.flex = std::exchange(child->flex, 0);
  const auto parent = std::ranges::find(candidate.nodes, child->parent, &Node::id);
  if (parent != candidate.nodes.end() && parent->initial_page == id) parent->initial_page = wrapper_id;
  child->parent = wrapper_id;
  candidate.nodes.insert(child, std::move(wrapper));
  if (!valid_document(candidate)) return std::nullopt;
  document = std::move(candidate);
  return wrapper_id;
}

void remove_subtree(Document& document, NodeId id) {
  if (!id || !find_node(document, id)) return;
  std::set<NodeId> descendants{id};
  bool expanded;
  do {
    expanded = false;
    for (const auto& node : document.nodes)
      if (descendants.contains(node.parent)) expanded |= descendants.insert(node.id).second;
  } while (expanded);
  std::erase_if(document.nodes, [&](const Node& node) { return descendants.contains(node.id); });
  for (auto& node : document.nodes) {
    if (descendants.contains(node.initial_page)) node.initial_page = 0;
    if (descendants.contains(node.header_action)) node.header_action = 0;
  }
}

void History::reset(Document document) {
  document_ = std::move(document);
  undo_.clear();
  redo_.clear();
}

bool History::commit(Document document) {
  if (document == document_ || !encode_document(document)) return false;
  push_snapshot(undo_, document_);
  document_ = std::move(document);
  redo_.clear();
  return true;
}

bool History::restore(std::vector<Document>& from, std::vector<Document>& to) {
  if (from.empty()) return false;
  const auto next_id = document_.next_id;
  push_snapshot(to, document_);
  document_ = std::move(from.back());
  from.pop_back();
  document_.next_id = std::max(next_id, document_.next_id);
  return true;
}

bool History::undo() { return restore(undo_, redo_); }

bool History::redo() { return restore(redo_, undo_); }

}  // namespace plainroot::designer
