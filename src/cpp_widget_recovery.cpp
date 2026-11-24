#include "cpp_view_reader.hpp"

#include "component_appearance.hpp"
#include "layout_choices.hpp"
#include "picker_properties.hpp"
#include "rich_text_properties.hpp"

#include <charconv>
#include <cmath>
#include <cstdio>

namespace plainroot::designer::cpp {
namespace {

std::optional<std::string> string_literal(std::string_view token) {
  if (token.size() < 2 || token.front() != '"' || token.back() != '"') return std::nullopt;
  std::string result;
  for (std::size_t index = 1; index + 1 < token.size(); ++index) {
    if (token[index] != '\\') {
      result += token[index];
      continue;
    }
    if (++index + 1 >= token.size()) return std::nullopt;
    switch (const auto escape = token[index]) {
      case 'n': result += '\n'; break;
      case 't': result += '\t'; break;
      case 'r': result += '\r'; break;
      case '\\': case '"': result += escape; break;
      default: return std::nullopt;
    }
  }
  return result;
}

}  // namespace

std::optional<Text> Reader::literal(TSNode expression) const {
  if (is(expression, "string_literal")) {
    if (auto value = string_literal(bytes(expression))) return Text{std::move(*value), false};
  }
  if (is(expression, "concatenated_string")) {
    Text value;
    for (const auto part : children(expression)) {
      const auto word = string_literal(bytes(part));
      if (!word) return std::nullopt;
      value.value += *word;
    }
    return value;
  }
  if (generated_append_ && (call(expression) == "translate" || call(expression) == "copy_translate")) {
    const auto args = children(field(expression, "arguments"));
    if (args.size() == 2 && is(args.front(), "string_literal")) {
      if (auto value = string_literal(bytes(args.front()))) return Text{std::move(*value), true};
    }
  }
  if (is(expression, "call_expression") && call(expression).ends_with(".data") &&
      children(field(expression, "arguments")).empty()) {
    const auto object = field(field(expression, "function"), "argument");
    return binding(ref(object)).text;
  }
  return binding(ref(expression)).text;
}

std::optional<double> Reader::number(TSNode expression) const {
  auto token = bytes(expression);
  if (token == "true") return 1;
  if (token == "false") return 0;
  if (!is(expression, "number_literal") || token.empty()) return std::nullopt;
  if (token.back() == 'f' || token.back() == 'F' || token.back() == 'u' || token.back() == 'U')
    token.remove_suffix(1);
  double value = 0;
  const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), value);
  return error == std::errc{} && end == token.data() + token.size() && std::isfinite(value)
      ? std::optional(value) : std::nullopt;
}

bool Reader::integer(TSNode expression, unsigned& target, unsigned min, unsigned max) const {
  const auto value = number(expression);
  if (!value || *value < min || *value > max || std::trunc(*value) != *value) return false;
  target = static_cast<unsigned>(*value);
  return true;
}

std::optional<std::int32_t> Reader::selection_value(TSNode expression) const {
  auto value = number(expression);
  if (!value && is(expression, "unary_expression") && bytes(field(expression, "operator")) == "-") {
    value = number(field(expression, "argument"));
    if (value) *value = -*value;
  }
  if (!value || *value < std::numeric_limits<std::int32_t>::min() ||
      *value > std::numeric_limits<std::int32_t>::max() || std::trunc(*value) != *value)
    return std::nullopt;
  return static_cast<std::int32_t>(*value);
}

std::optional<Text> Reader::counted_text(TSNode pointer, TSNode size) const {
  const auto value = literal(pointer);
  if (!value) return std::nullopt;
  if (number(size) == static_cast<double>(value->value.size())) return value;
  if (!generated_append_ || call(size) != "length" || !call(pointer).ends_with(".data")) return std::nullopt;
  const auto args = children(field(size, "arguments"));
  return args.size() == 1 && ref(args.front()) == ref(field(field(pointer, "function"), "argument"))
      ? value : std::nullopt;
}

std::optional<CarouselLabels> Reader::carousel_labels(TSNode initializer) const {
  if (!is(initializer, "initializer_list")) return std::nullopt;
  const auto args = children(initializer);
  if (args.size() != 7 || (!is(args[0], "sizeof_expression") && !number(args[0]))) return std::nullopt;
  const auto previous = counted_text(args[1], args[2]);
  const auto next = counted_text(args[3], args[4]);
  const auto title = counted_text(args[5], args[6]);
  if (!previous || !next || !title) return std::nullopt;
  return CarouselLabels{*previous, *next, *title};
}

std::optional<std::string> Reader::civil_date(TSNode initializer) const {
  if (!is(initializer, "initializer_list")) return std::nullopt;
  const auto fields = children(initializer);
  unsigned year = 0, month = 0, day = 0;
  if (fields.size() != 4 || !is(fields[0], "sizeof_expression") ||
      !integer(fields[1], year, 1, 9999) || !integer(fields[2], month, 1, 12) ||
      !integer(fields[3], day, 1, 31))
    return std::nullopt;
  std::array<char, 11> text{};
  if (std::snprintf(text.data(), text.size(), "%04u-%02u-%02u", year, month, day) != 10 ||
      !parse_civil_date(text.data()))
    return std::nullopt;
  return std::string(text.data());
}

std::optional<std::string> Reader::wall_time(TSNode initializer) const {
  if (!is(initializer, "initializer_list")) return std::nullopt;
  const auto fields = children(initializer);
  unsigned hour = 0, minute = 0;
  if (fields.size() != 5 || !is(fields[0], "sizeof_expression") ||
      !integer(fields[1], hour, 0, 23) || !integer(fields[2], minute, 0, 59) ||
      number(fields[3]) != 0 || number(fields[4]) != 0)
    return std::nullopt;
  std::array<char, 6> text{};
  if (std::snprintf(text.data(), text.size(), "%02u:%02u", hour, minute) != 5)
    return std::nullopt;
  return std::string(text.data());
}

bool Reader::picker_options(Widget& widget, Kind kind, TSNode initializer) const {
  if (!is(initializer, "initializer_list")) return false;
  const auto fields = children(initializer);
  if (fields.size() != (kind == Kind::date_picker ? 19U : 11U) ||
      !is(fields[0], "sizeof_expression"))
    return false;
  auto& node = widget.node;
  auto& picker = node.picker;
  const auto label = [&](TSNode field, std::string& output, bool optional) {
    if (!is(field, "initializer_list")) return false;
    const auto parts = children(field);
    if (optional && parts.empty()) return true;
    if (parts.size() != 2) return false;
    const auto text = counted_text(parts[0], parts[1]);
    if (!text || !valid_label(text->value)) return false;
    output = text->value;
    if (text->translated) issue(widget, Issue::unmapped_text_metadata, range(parts[0]), "picker text context");
    return true;
  };
  if (kind == Kind::date_picker) {
    if (number(fields[1]) != 1 || number(fields[9]) != 0 || number(fields[10]) != 0 ||
        bytes(fields[12]) != "nullptr" || number(fields[13]) != 0 ||
        bytes(fields[14]) != "nullptr" || number(fields[15]) != 0)
      return false;
    const auto initial = civil_date(fields[2]);
    if (!initial || !label(fields[16], node.label, false)) return false;
    node.value = *initial;
    const std::array optional_dates{&picker.today, &picker.minimum, &picker.maximum};
    for (std::size_t index = 0; index < optional_dates.size(); ++index) {
      const auto offset = 3 + index * 2;
      if (number(fields[offset]) == 1) {
        const auto date = civil_date(fields[offset + 1]);
        if (!date) return false;
        *optional_dates[index] = *date;
      } else if (number(fields[offset]) != 0) {
        return false;
      }
    }
    if (bytes(fields[11]) != "PLAINROOT_UI_DATE_PICKER_FIRST_WEEKDAY_LOCALE") {
      unsigned weekday = 0;
      if (!integer(fields[11], weekday, 0, 6)) return false;
      picker.first_weekday = weekday;
    }
  } else {
    const auto initial = wall_time(fields[1]);
    unsigned hours = 0;
    if (!initial || !integer(fields[2], hours, 0, 1) || !label(fields[8], node.label, false))
      return false;
    node.value = *initial;
    picker.hour_cycle = hours == 0 ? 12 : 24;
    if (bytes(fields[3]) == "PLAINROOT_UI_TIME_PICKER_INPUT") picker.mode = "input";
    else if (bytes(fields[3]) != "PLAINROOT_UI_TIME_PICKER_DIAL") return false;
    for (std::size_t index = 0; index < time_picker_labels.size(); ++index)
      if (!label(fields[4 + index], picker.*time_picker_labels[index].value, hours != 0 && index < 2))
        return false;
  }
  if (bytes(fields[fields.size() - 2]) != "nullptr")
    issue(widget, Issue::host_callback, range(fields[fields.size() - 2]), "picker change callback");
  return valid_picker(node);
}

bool Reader::paging_labels(Widget& widget, const CarouselLabels& labels) const {
  if (!valid_label(labels.previous.value) || !valid_label(labels.next.value) || !valid_label(labels.title.value))
    return false;
  widget.node.previous_label = labels.previous.value;
  widget.node.next_label = labels.next.value;
  widget.node.label = labels.title.value;
  if (labels.previous.translated || labels.next.translated || labels.title.translated)
    issue(widget, Issue::unmapped_text_metadata, widget.source, "navigation text contexts");
  return true;
}

bool Reader::caption(Widget& widget, TSNode pointer, TSNode size) const {
  const auto value = counted_text(pointer, size);
  if (!value || !valid_label(value->value)) return false;
  widget.node.label = value->value;
  if (value->translated) issue(widget, Issue::unmapped_text_metadata, range(pointer), "context");
  return true;
}

void Reader::flex(Widget& widget, TSNode argument, double expected) const {
  if ((flex_kinds & kind_mask(widget.node.kind)) != 0 &&
      integer(argument, widget.node.flex, 0, maximum_flex_weight)) return;
  if (number(argument) != expected) issue(widget, Issue::unsupported_property, range(argument), "flex");
}

std::string Reader::action(TSNode callback) const {
  const auto name = ref(callback);
  if (valid_action_id(name)) return name;
  if (!generated_append_ || !is(callback, "lambda_expression")) return {};
  std::vector<TSNode> pending{field(callback, "body")};
  std::string result;
  while (!pending.empty()) {
    const auto current = pending.back();
    pending.pop_back();
    if (call(current) == "owner.action") {
      const auto args = children(field(current, "arguments"));
      if (args.size() != 2 || !result.empty()) return {};
      const auto candidate = literal(args.back());
      if (!candidate || !valid_action_id(candidate->value)) return {};
      result = candidate->value;
    } else {
      for (const auto child : children(current)) pending.push_back(child);
    }
  }
  return result;
}

std::optional<std::string> Reader::bundled_icon(TSNode expression) const {
  constexpr std::string_view prefix = "PLAINROOT_UI_ICON_";
  const auto token = bytes(expression);
  if (token.starts_with(prefix)) {
    std::string name;
    for (char byte : token.substr(prefix.size()))
      name += byte >= 'A' && byte <= 'Z' ? static_cast<char>(byte - 'A' + 'a') : byte;
    if (bundled_icon_id(name) != 0) return name;
    return std::nullopt;
  }
  unsigned value = 0;
  if (!integer(expression, value, 0, PLAINROOT_UI_ICON_COUNT - 1)) return std::nullopt;
  if (value == 0) return std::string{};
  if (const auto* name = plainroot_ui_icon_name_v1(value)) return std::string{name};
  return std::nullopt;
}

bool Reader::known_widget(Widget& widget, std::string_view name, const std::vector<TSNode>& args) {
  auto& node = widget.node;
  const auto select = [&](const LayoutChoice& property, TSNode expression) {
    const auto found = std::ranges::find(property.options, bytes(expression), &AppearanceOption::cpp_constant);
    if (found == property.options.end()) return false;
    property.set(node, *found);
    return true;
  };
  if (name == "plainroot_toolkit_model_table_create_v1" && args.size() == 7) {
    const auto values = binding(ref(args[1])).table_records;
    unsigned count = 0;
    if (!is(values, "initializer_list") || !integer(args[2], count, 1, maximum_table_columns)) return false;
    const auto rows = children(values);
    if (rows.size() != count) return false;
    for (const auto row : rows) {
      const auto fields = children(row);
      unsigned weight = 0;
      if (!is(row, "initializer_list") || fields.size() != 4 || !is(fields.front(), "sizeof_expression") ||
          !integer(fields[3], weight, 0, 100)) return false;
      const auto header = counted_text(fields[1], fields[2]);
      if (!header || !valid_label(header->value)) return false;
      node.table.columns.push_back({{}, header->value, weight});
    }
    node.kind = Kind::table;
    flex(widget, args[5]);
    return caption(widget, args[3], args[4]);
  }
  if (name == "plainroot_ui_box_create_v1" && args.size() == 4) {
    const auto axis = bytes(args[1]);
    if (axis != "PLAINROOT_UI_AXIS_HORIZONTAL" && axis != "PLAINROOT_UI_AXIS_VERTICAL") return false;
    node.kind = axis == "PLAINROOT_UI_AXIS_HORIZONTAL" ? Kind::row : Kind::column;
    flex(widget, args[3]);
    return integer(args[2], node.spacing);
  }
  if (name == "plainroot_ui_padding_create_v1" && args.size() == 6) {
    node.kind = Kind::padding;
    if (!integer(args[1], node.padding)) return false;
    for (std::size_t index = 2; index <= 4; ++index)
      if (number(args[index]) != node.padding) return false;
    flex(widget, args[5]);
    return true;
  }
  if ((name == "plainroot_ui_vertical_scroll_area_create_v1" ||
       name == "plainroot_ui_scroll_area_create_v1") && args.size() == 4) {
    const bool vertical = name == "plainroot_ui_vertical_scroll_area_create_v1";
    node.kind = vertical ? Kind::scroll : Kind::scroll_area;
    flex(widget, args[3], vertical ? 1 : 0);
    if (!integer(args[1], node.viewport_width, 0, maximum_scroll_extent))
      issue(widget, Issue::unsupported_property, range(args[1]), "viewport_width");
    if (!integer(args[2], node.viewport_height, 0, maximum_scroll_extent))
      issue(widget, Issue::unsupported_property, range(args[2]), "viewport_height");
    return true;
  }
  if (name == "plainroot_ui_horizontal_scroll_area_create_v1" && args.size() == 3) {
    node.kind = Kind::horizontal_scroll;
    flex(widget, args[2]);
    return integer(args[1], node.viewport_width, 0, maximum_scroll_extent);
  }
  if (name == "plainroot_ui_adaptive_grid_create_v1" && args.size() == 6) {
    node.kind = Kind::adaptive_grid;
    flex(widget, args[5]);
    return integer(args[1], node.minimum_width, 80, 4096) && integer(args[2], node.columns, 1, 12) &&
        integer(args[3], node.spacing) && number(args[4]) == node.spacing;
  }
  if (name == "plainroot_ui_grid_create_v1" && args.size() == 5) {
    node.kind = Kind::grid;
    flex(widget, args[4]);
    return integer(args[1], node.columns, 1, 12) && integer(args[2], node.spacing) &&
        integer(args[3], node.row_spacing);
  }
  if (name == "plainroot_ui_wrap_create_v1" && args.size() == 4) {
    node.kind = Kind::wrap;
    flex(widget, args[3]);
    return integer(args[1], node.spacing) && integer(args[2], node.row_spacing);
  }
  if (name == "plainroot_ui_adaptive_box_create_v1" && args.size() == 6) {
    node.kind = Kind::adaptive_box;
    flex(widget, args[5]);
    return select(compact_axis, args[1]) && select(expanded_axis, args[2]) &&
        integer(args[3], node.breakpoint, 240, 3840) && integer(args[4], node.spacing);
  }
  if (name == "plainroot_ui_alignment_create_v1" && args.size() == 4) {
    node.kind = Kind::alignment;
    flex(widget, args[3]);
    return select(horizontal_alignment, args[1]) && select(vertical_alignment, args[2]);
  }
  if (name == "plainroot_ui_centered_row_create_v1" && args.size() == 3) {
    node.kind = Kind::centered_row;
    flex(widget, args[2]);
    return integer(args[1], node.spacing);
  }
  if (name == "plainroot_ui_overlay_create_v1" && args.size() == 2) {
    node.kind = Kind::overlay;
    flex(widget, args[1]);
    return true;
  }
  if (name == "plainroot_ui_form_field_create_v1" && args.size() == 7) {
    node.kind = Kind::form_field;
    flex(widget, args[6]);
    if (bytes(args[3]) != "nullptr" || number(args[4]) != 0) {
      const auto text = counted_text(args[3], args[4]);
      if (!text || !valid_form_description(text->value)) return false;
      node.form_description = text->value;
      if (text->translated)
        issue(widget, Issue::unmapped_text_metadata, range(args[3]), "supporting text context");
    }
    return integer(args[5], node.form_spacing, 0, 64) && caption(widget, args[1], args[2]);
  }
  if (name == "plainroot_ui_pagination_create_v1" && args.size() == 10) {
    node.kind = Kind::pagination;
    flex(widget, args[7]);
    if (bytes(args[8]) != "nullptr") issue(widget, Issue::host_callback, range(args[8]), "page observer");
    const auto previous = counted_text(args[1], args[2]);
    const auto next = counted_text(args[3], args[4]);
    const auto title = counted_text(args[5], args[6]);
    return previous && next && title && paging_labels(widget, {*previous, *next, *title});
  }
  if (name == "plainroot_ui_carousel_create_v1" && args.size() == 3) {
    node.kind = Kind::carousel;
    flex(widget, args[2]);
    if (!bytes(args[1]).starts_with('&')) return false;
    const auto options = binding(ref(field(args[1], "argument"))).carousel;
    return options && paging_labels(widget, *options);
  }
  if ((name == "plainroot_ui_date_picker_create_v1" ||
       name == "plainroot_ui_time_picker_create_v1") && args.size() == 3) {
    node.kind = name == "plainroot_ui_date_picker_create_v1" ? Kind::date_picker : Kind::time_picker;
    flex(widget, args[2]);
    if (!bytes(args[1]).starts_with('&')) return false;
    const auto options = binding(ref(field(args[1], "argument"))).picker_options;
    return picker_options(widget, node.kind, options);
  }
  if ((name == "plainroot_ui_list_create_v1" || name == "plainroot_ui_list_item_create_v1") &&
      args.size() == 2) {
    node.kind = name == "plainroot_ui_list_create_v1" ? Kind::list : Kind::list_item;
    flex(widget, args[1]);
    return true;
  }
  if (name == "plainroot_ui_toolbar_create_v1" && args.size() == 4) {
    node.kind = Kind::toolbar;
    flex(widget, args[3]);
    return caption(widget, args[1], args[2]);
  }
  if (name == "plainroot_ui_tabs_create_v1" && args.size() == 2) {
    node.kind = Kind::tabs;
    flex(widget, args[1]);
    return true;
  }
  if (name == "plainroot_ui_view_switcher_create_v1" && args.size() == 2) {
    node.kind = Kind::view_switcher;
    flex(widget, args[1]);
    return true;
  }
  if (name == "plainroot_ui_dropdown_create_v1" && args.size() == 6) {
    node.kind = Kind::dropdown;
    flex(widget, args[3]);
    return caption(widget, args[1], args[2]);
  }
  if ((name == "plainroot_ui_radio_group_create_v1" || name == "plainroot_ui_list_box_create_v1") &&
      args.size() == 5) {
    node.kind = name == "plainroot_ui_radio_group_create_v1" ? Kind::radio_group : Kind::list_box;
    flex(widget, args[2]);
    return integer(args[1], node.spacing);
  }
  if (name == "plainroot_ui_button_group_create_v1" && args.size() == 4) {
    node.kind = Kind::button_group;
    flex(widget, args[1]);
    return true;
  }
  if (name == "plainroot_ui_disclosure_create_v1" && args.size() == 7) {
    node.kind = Kind::disclosure;
    const auto expanded = number(args[3]);
    if (expanded != 0 && expanded != 1) return false;
    node.expanded = expanded == 1;
    flex(widget, args[4]);
    if (bytes(args[5]) != "nullptr")
      issue(widget, Issue::unsupported_property, range(args[5]), "expanded callback");
    return caption(widget, args[1], args[2]);
  }
  if (name == "plainroot_ui_tab_create_v1" && args.size() == 3) {
    node.kind = Kind::tab_page;
    return caption(widget, args[1], args[2]);
  }
  if (name == "plainroot_ui_split_pane_create_v1" && args.size() == 7) {
    node.kind = Kind::split_pane;
    flex(widget, args[6]);
    const auto ratio = number(args[2]);
    if (!ratio || *ratio < 0 || *ratio > 1) return false;
    const auto scaled = *ratio * 100;
    if (std::abs(scaled - std::round(scaled)) > 1e-8) return false;
    node.first_percent = static_cast<unsigned>(std::round(scaled));
    return select(split_axis, args[1]) && integer(args[3], node.first_minimum, 0, 4096) &&
        integer(args[4], node.second_minimum, 0, 4096) && integer(args[5], node.divider_size, 1, 64);
  }
  if (name == "plainroot_ui_label_create_v1" && args.size() == 5) {
    node.kind = Kind::label;
    if (bytes(args[3]) != "PLAINROOT_UI_COLOR_ON_SURFACE_V3")
      issue(widget, Issue::unsupported_property, range(args[3]), "color");
    flex(widget, args[4]);
    return caption(widget, args[1], args[2]);
  }
  if ((name == "plainroot_ui_chip_create_v1" && args.size() == 8) ||
      (name == "plainroot_ui_chip_create_v2" && args.size() == 9)) {
    const auto token = bytes(args[1]);
    const auto type = number(args[1]);
    const auto face = std::ranges::find_if(chip_faces, [&](const ChipFace& candidate) {
      return candidate.cpp_constant == token || type == static_cast<double>(candidate.value);
    });
    if (face == chip_faces.end()) return false;
    node.kind = face->kind;
    const bool filter = node.kind == Kind::filter_chip;
    const auto checked = number(args[4]);
    const bool explicit_indicator = args.size() == 9;
    const auto indicator = explicit_indicator ? number(args[5]) : std::optional<double>(filter);
    if ((checked != 0 && checked != 1) || (indicator != 0 && indicator != 1) ||
        (!filter && (checked == 1 || indicator == 1))) return false;
    node.checked = checked == 1;
    node.hide_selection_indicator = filter && indicator == 0;
    const std::size_t weight = explicit_indicator ? 6 : 5;
    flex(widget, args[weight]);
    if (filter) {
      if (bytes(args[weight + 1]) != "nullptr")
        issue(widget, Issue::host_callback, range(args[weight + 1]), "binding");
    } else {
      node.action = action(args[weight + 1]);
      if (node.action.empty()) node.action = "imported.activate";
      issue(widget, Issue::host_callback, range(args[weight + 1]), "action");
    }
    return caption(widget, args[2], args[3]);
  }
  if (name == "plainroot_ui_input_chip_create_v1" && args.size() == 6) {
    node.kind = Kind::input_chip;
    flex(widget, args[3]);
    node.action = action(args[4]);
    if (node.action.empty()) node.action = "imported.remove";
    issue(widget, Issue::host_callback, range(args[4]), "remove action");
    return caption(widget, args[1], args[2]);
  }
  if (name == "plainroot_ui_split_button_create_v1" && args.size() == 7) {
    node.kind = Kind::split_button;
    node.action = action(args[4]);
    node.secondary_action = action(args[5]);
    if (node.action.empty())
      node.action = node.secondary_action == "imported.activate" ? "imported.primary" : "imported.activate";
    if (node.secondary_action.empty())
      node.secondary_action = node.action == "imported.options" ? "imported.secondary" : "imported.options";
    if (node.action == node.secondary_action) return false;
    issue(widget, Issue::host_callback, range(args[4]), "action");
    issue(widget, Issue::host_callback, range(args[5]), "secondary_action");
    flex(widget, args[3]);
    return caption(widget, args[1], args[2]);
  }
  if (name == "plainroot_ui_button_create_v1" && args.size() == 6) {
    node.kind = Kind::button;
    node.action = action(args[4]);
    if (node.action.empty()) node.action = "imported.activate";
    issue(widget, Issue::host_callback, range(args[4]), "action");
    flex(widget, args[3]);
    return caption(widget, args[1], args[2]);
  }
  if (((name == "plainroot_ui_icon_button_create_v1" || name == "plainroot_ui_extended_fab_create_v1") &&
       args.size() == 7) || ((name == "plainroot_ui_toggle_icon_button_create_v1" ||
                            name == "plainroot_ui_fab_create_v1") && args.size() == 8)) {
    node.kind = name == "plainroot_ui_icon_button_create_v1" ? Kind::icon_button
        : name == "plainroot_ui_toggle_icon_button_create_v1" ? Kind::toggle_icon_button
        : name == "plainroot_ui_fab_create_v1" ? Kind::fab : Kind::extended_fab;
    const auto icon = bundled_icon(args[1]);
    if (!icon || (icon->empty() && node.kind != Kind::extended_fab)) return false;
    node.icon = *icon;
    std::size_t weight = 4;
    if (node.kind == Kind::fab) {
      const auto size = std::ranges::find(fab_sizes, bytes(args[4]), &AppearanceOption::cpp_constant);
      if (size == fab_sizes.end()) return false;
      node.appearance = size->token;
      ++weight;
    } else if (node.kind == Kind::toggle_icon_button) {
      const auto checked = number(args[4]);
      if (checked != 0 && checked != 1) return false;
      node.checked = checked == 1;
      ++weight;
    }
    flex(widget, args[weight]);
    if (is_action_button(node.kind)) {
      node.action = action(args[weight + 1]);
      if (node.action.empty()) node.action = "imported.activate";
      issue(widget, Issue::host_callback, range(args[weight + 1]), "action");
    } else if (bytes(args[weight + 1]) != "nullptr") {
      issue(widget, Issue::host_callback, range(args[weight + 1]), "binding");
    }
    return caption(widget, args[2], args[3]);
  }
  if ((name == "plainroot_ui_switch_create_v1" || name == "plainroot_ui_checkbox_create_v1") &&
      args.size() == 7) {
    node.kind = name == "plainroot_ui_switch_create_v1" ? Kind::toggle : Kind::checkbox;
    const auto checked = number(args[3]);
    if (checked != 0 && checked != 1) return false;
    node.checked = checked == 1;
    if (bytes(args[5]) != "nullptr") issue(widget, Issue::host_callback, range(args[5]), "binding");
    flex(widget, args[4]);
    return caption(widget, args[1], args[2]);
  }
  if (name == "plainroot_ui_card_create_v1" && args.size() == 3) {
    node.kind = Kind::card;
    const auto variant = std::ranges::find(card_variants, bytes(args[1]), &AppearanceOption::cpp_constant);
    if (variant == card_variants.end()) return false;
    node.appearance = variant->token;
    flex(widget, args[2]);
    return true;
  }
  if (name == "plainroot_ui_callout_create_v1" && args.size() == 3) {
    node.kind = Kind::callout;
    const auto tone = std::ranges::find(callout_tones, bytes(args[1]), &AppearanceOption::cpp_constant);
    if (tone == callout_tones.end()) return false;
    node.appearance = tone->token;
    flex(widget, args[2]);
    return true;
  }
  if (name == "plainroot_ui_divider_create_v1" && args.size() == 4) {
    node.kind = Kind::divider;
    const auto orientation = std::ranges::find(divider_orientations, bytes(args[1]),
                                                &AppearanceOption::cpp_constant);
    if (orientation == divider_orientations.end()) return false;
    node.appearance = orientation->token;
    if (bytes(args[2]) != "PLAINROOT_UI_COLOR_OUTLINE_VARIANT_V3")
      issue(widget, Issue::unsupported_property, range(args[2]), "color");
    flex(widget, args[3]);
    return true;
  }
  if (((name == "plainroot_ui_text_field_create_v1" || name == "plainroot_ui_search_field_create_v1" ||
        name == "plainroot_ui_password_field_create_v1") && args.size() == 9) ||
      (name == "plainroot_ui_text_area_create_v1" && args.size() == 10)) {
    const bool multiline = args.size() == 10;
    node.kind = multiline ? Kind::text_area
        : name == "plainroot_ui_search_field_create_v1" ? Kind::search_field
        : name == "plainroot_ui_password_field_create_v1" ? Kind::password_field : Kind::text_field;
    const auto initial = counted_text(args[1], args[2]);
    const auto hint = counted_text(args[3], args[4]);
    if (!initial || initial->value.size() > maximum_value_bytes || !hint) return false;
    if (node.kind == Kind::password_field) {
      if (!initial->value.empty()) issue(widget, Issue::unsupported_property, range(args[1]), "password initial value");
    } else {
      node.value = initial->value;
    }
    if (has_placeholder(node.kind)) {
      if ((!hint->value.empty() && !valid_label(hint->value)) ||
          !integer(args[5], node.max_bytes, 1, maximum_value_bytes) ||
          node.value.size() > node.max_bytes || (multiline && !integer(args[6], node.visible_lines, 1, 100)) ||
          (!multiline && node.value.find_first_of("\r\n\t") != std::string::npos)) return false;
      node.placeholder = hint->value;
    } else if (number(args[5]) != maximum_value_bytes || !hint->value.empty()) {
      issue(widget, Issue::unsupported_property, range(args[3]), "text field bounds");
    }
    if (hint->translated) issue(widget, Issue::unmapped_text_metadata, range(args[3]), "context");
    const std::size_t weight = multiline ? 7 : 6;
    flex(widget, args[weight]);
    if (bytes(args[weight + 1]) != "nullptr")
      issue(widget, Issue::host_callback, range(args[weight + 1]), "binding");
    return true;
  }
  if (name == "plainroot_ui_link_create_v1" && args.size() == 8) {
    node.kind = Kind::link;
    flex(widget, args[5]);
    const auto destination = counted_text(args[3], args[4]);
    if (generated_append_ && bytes(args[6]) == "link_action" &&
        destination && !destination->translated && valid_action_id(destination->value))
      node.action = destination->value;
    else {
      node.action = "imported.link";
      issue(widget, Issue::host_callback, range(args[6]), "link target policy");
    }
    return caption(widget, args[1], args[2]);
  }
  const bool image = name == "plainroot_ui_image_create_v1" || name == "plainroot_ui_image_create_v2";
  const bool icon = name == "plainroot_ui_icon_create_v1" || name == "plainroot_ui_icon_create_v2";
  if (image || icon) {
    const bool v2 = name.ends_with("_v2");
    const std::size_t label = image ? 7 : 4;
    if (args.size() != (label + (v2 ? 4 : 3))) return false;
    node.kind = image ? Kind::image : Kind::icon;
    if (v2) {
      unsigned decorative = 0;
      if (!integer(args[label + 2], decorative, 0, 1)) return false;
      node.decorative = decorative != 0;
    }
    flex(widget, args.back());
    const auto styles = appearance_options(node.kind);
    const auto style = std::ranges::find(styles, bytes(args[label - 1]), &AppearanceOption::cpp_constant);
    if (style == styles.end()) return false;
    if (style != styles.begin()) node.appearance = style->token;
    if (image) {
      if (!integer(args[4], node.image_width, 1, maximum_scroll_extent) ||
          !integer(args[5], node.image_height, 1, maximum_scroll_extent)) return false;
      node.image_resource = "image";
      if (!generated_append_ || number(args[1]) != 0)
        issue(widget, Issue::unsupported_property, range(args[1]), "host image resource");
    } else {
      const auto glyph = bundled_icon(args[1]);
      if (!glyph || !integer(args[2], node.icon_size, 1, maximum_scroll_extent)) return false;
      node.icon = *glyph;
    }
    if (node.decorative) return bytes(args[label]) == "nullptr" && number(args[label + 1]) == 0;
    return caption(widget, args[label], args[label + 1]);
  }
  if (name == "plainroot_ui_rich_text_create_v1" && args.size() == 3) {
    node.kind = Kind::paragraph;
    if (number(args[1]) != 0) issue(widget, Issue::unsupported_property, range(args[1]), "width");
    widget.rich_text_flex = args[2];
    return true;
  }
  if (name == "plainroot_ui_code_block_create_v1" && args.size() == 6) {
    node.kind = Kind::code_block;
    const auto source = counted_text(args[1], args[2]);
    unsigned rows = 0;
    if (!source || source->translated || !valid_paragraph_text(source->value) ||
        !integer(args[3], node.viewport_width, 0, maximum_scroll_extent) ||
        !integer(args[4], rows, 0, 100)) return false;
    node.value = source->value;
    node.visible_lines = rows == 0 ? 6 : rows;
    flex(widget, args[5]);
    return true;
  }
  if (name == "plainroot_ui_progress_indicator_create_v1" && args.size() == 5) {
    node.kind = Kind::progress_indicator;
    const auto shape = std::ranges::find(progress_shapes, bytes(args[1]), &AppearanceOption::cpp_constant);
    const auto mode = number(args[2]);
    const auto value = number(args[3]);
    if (shape == progress_shapes.end() || (mode != 0 && mode != 1) || !value ||
        !std::isfinite(*value) || *value < 0 || *value > 1)
      return false;
    const double percent = *value * 100.0;
    if (std::abs(percent - std::round(percent)) > 1e-7) return false;
    node.appearance = shape->token;
    node.indeterminate = mode == 0;
    node.progress_percent = static_cast<unsigned>(std::round(percent));
    flex(widget, args[4]);
    return true;
  }
  return false;
}

void Reader::mount_slot(std::size_t target, TSNode id, TSNode at) {
  if (target == no_widget || widgets_[target].opaque) return;
  auto& item = widgets_[target];
  const auto token = literal(id);
  if (!token || token->value.empty() || !valid_numeric_key(token->value) ||
      !is_layout(item.node.kind) || !item.children.empty()) {
    issue(item, Issue::host_callback, range(at), "slot");
    return;
  }
  if (item.node.flex != 1) issue(item, Issue::slot_flex, range(at), "flex");
  item.node = {};
  item.node.kind = Kind::slot;
  item.node.label = item.node.value = token->value;
  issue(item, Issue::host_callback, range(at), "slot");
}

void Reader::property(std::string_view name, std::size_t target, const std::vector<TSNode>& args, TSNode at) {
  if (target == no_widget) return;
  auto& item = widgets_[target];
  const auto options = appearance_options(item.node.kind);
  if (supports_tooltip(item.node.kind) && ((name == "plainroot_ui_widget_set_tooltip_v1" && args.size() == 3) ||
      (name == "plainroot_ui_widget_set_rich_tooltip_v1" && args.size() == 5))) {
    const auto title = counted_text(args[1], args[2]);
    const auto details = args.size() == 5 ? counted_text(args[3], args[4]) : std::optional<Text>(Text{});
    if (title && details && !title->value.empty() && (args.size() == 3 || !details->value.empty()) &&
        valid_tooltip({title->value, details->value})) {
      item.node.tooltip = {title->value, details->value};
      if (title->translated || details->translated)
        issue(item, Issue::unmapped_text_metadata, range(at), "tooltip context");
      return;
    }
  } else if (supports_badge(item.node.kind) && name == "plainroot_ui_widget_set_badge_v1" && args.size() == 6) {
    const auto variant = bytes(args[1]);
    const auto description = counted_text(args[4], args[5]);
    const auto label = variant == "PLAINROOT_UI_BADGE_DOT" && bytes(args[2]) == "nullptr" && number(args[3]) == 0
        ? std::optional<Text>(Text{}) : counted_text(args[2], args[3]);
    if (description && label && !description->value.empty() &&
        ((variant == "PLAINROOT_UI_BADGE_DOT" && label->value.empty()) ||
         (variant == "PLAINROOT_UI_BADGE_LABEL" && !label->value.empty())) &&
        valid_badge({description->value, label->value})) {
      item.node.badge = {description->value, label->value};
      if (description->translated || label->translated)
        issue(item, Issue::unmapped_text_metadata, range(at), "badge context");
      return;
    }
  } else if ((name == "plainroot_ui_label_set_typography_v1" && item.node.kind == Kind::label) ||
      (name == "plainroot_ui_button_set_style_v1" &&
       (item.node.kind == Kind::button || item.node.kind == Kind::split_button))) {
    if (args.size() == 2) {
      const auto value = std::ranges::find(options, bytes(args[1]), &AppearanceOption::cpp_constant);
      if (value != options.end()) {
        item.node.appearance = value->token;
        return;
      }
    }
  } else if (name == "append_rich_span" && generated_append_ && args.size() == 6 &&
             (item.node.kind == Kind::paragraph || item.node.kind == Kind::rich_text) && item.node.value.empty()) {
    const auto id = literal(args[1]);
    const auto message = literal(args[3]);
    const auto action = literal(args[5]);
    const auto style = std::ranges::find(rich_text_styles, bytes(args[4]), &AppearanceOption::cpp_constant);
    if (id && message && action && style != rich_text_styles.end()) {
      auto spans = item.node.spans;
      spans.push_back({id->value, message->value, std::string(style->token), action->value});
      if (valid_rich_spans(spans)) {
        item.node.kind = Kind::rich_text;
        item.node.spans = std::move(spans);
        issue(item, Issue::unmapped_text_metadata, range(args[2]), "span context");
        return;
      }
    }
  } else if (name == "plainroot_ui_rich_text_append_v1" && item.node.kind == Kind::paragraph &&
             args.size() == 9 && bytes(args[3]) == "PLAINROOT_UI_COLOR_ON_SURFACE_V3" &&
             number(args[4]) == 0 && bytes(args[5]) == "nullptr" && number(args[6]) == 0 &&
             bytes(args[7]) == "nullptr" && bytes(args[8]) == "nullptr") {
    if (const auto text = counted_text(args[1], args[2])) {
      item.node.value += text->value;
      if (text->translated) issue(item, Issue::unmapped_text_metadata, range(args[1]), "context");
      return;
    }
  } else if (name == "plainroot_ui_widget_set_accessible_name_v1" &&
             (item.node.kind == Kind::text_field || has_placeholder(item.node.kind) ||
              has_layout_name(item.node.kind) || has_selection_options(item.node.kind) ||
              item.node.kind == Kind::code_block || item.node.kind == Kind::progress_indicator ||
              item.node.kind == Kind::paragraph || item.node.kind == Kind::rich_text) &&
             args.size() == 3 && caption(item, args[1], args[2])) {
    return;
  } else if (name == "plainroot_ui_list_item_set_variant_v1" && item.node.kind == Kind::list_item &&
             args.size() == 2) {
    const auto variant = std::ranges::find(list_item_variants, bytes(args[1]), &AppearanceOption::cpp_constant);
    if (variant != list_item_variants.end()) {
      item.node.appearance = variant->token;
      return;
    }
  } else if (name == "record_progress" && item.node.kind == Kind::progress_indicator && args.size() == 2) {
    if (const auto key = literal(args[1]); key && !key->value.empty() && valid_numeric_key(key->value)) {
      item.node.progress_key = key->value;
      return;
    }
  } else if (name == "plainroot_ui_text_field_set_submit_callback_v1" && is_field_variant(item.node.kind) &&
             args.size() == 3) {
    const auto submit = action(args[1]);
    if (valid_action_id(submit)) {
      item.node.action = submit;
      return;
    }
  } else if (has_selection_options(item.node.kind) && args.size() == 2 &&
             name == "plainroot_ui_" + std::string(kind_name(item.node.kind)) + "_set_value_v1") {
    if (const auto value = selection_value(args[1])) {
      item.node.selection.initial = *value;
      item.selection_initialized = true;
      return;
    }
  } else if (name == "plainroot_ui_scroll_area_set_keyboard_navigation_v1" &&
             is_scroll_area(item.node.kind) && item.node.kind != Kind::scroll &&
             args.size() == 2 && number(args[1]) == 1) {
    return;
  } else if (name == "plainroot_ui_toolbar_set_end_slot_v1" && item.node.kind == Kind::toolbar &&
             args.size() == 2 && (number(args[1]) == 0 || number(args[1]) == 1)) {
    toolbar_last_item.set(item.node, toolbar_last_item_options[number(args[1]) == 1 ? 1 : 0]);
    return;
  } else if (((name == "plainroot_ui_tabs_set_active_v1" && item.node.kind == Kind::tabs) ||
              (name == "plainroot_ui_view_switcher_set_active_v1" && item.node.kind == Kind::view_switcher) ||
              (name == "plainroot_ui_carousel_set_active_v1" && item.node.kind == Kind::carousel)) &&
             args.size() == 2) {
    unsigned index = 0;
    if (integer(args[1], index, 0, maximum_nodes - 1) && index < item.children.size()) {
      item.initial_index = index;
      return;
    }
  } else if (name == "plainroot_ui_chip_set_selected_v1" && item.node.kind == Kind::filter_chip &&
             args.size() == 2 && (number(args[1]) == 0 || number(args[1]) == 1)) {
    item.node.checked = number(args[1]) == 1;
    return;
  } else if (name == "record_paged" && is_paged_widget(item.node.kind) && args.size() == 2) {
    if (const auto key = literal(args[1]); key && !key->value.empty() && valid_numeric_key(key->value)) {
      item.node.page_key = key->value;
      return;
    }
  } else if (name == "record_picker" && is_date_time_picker(item.node.kind) && args.size() == 2) {
    if (const auto key = literal(args[1]); key && !key->value.empty() && valid_numeric_key(key->value)) {
      item.node.picker.binding = key->value;
      return;
    }
  } else if (name == "record_table" && item.node.kind == Kind::table && args.size() == 6) {
    const auto collection = literal(args[2]);
    const auto key_type = std::ranges::find(table_key_constants, bytes(args[3]));
    const auto values = binding(ref(args[4])).table_records;
    auto& table = item.node.table;
    unsigned count = 0;
    if (collection && key_type != table_key_constants.end() && is(values, "initializer_list") &&
        integer(args[5], count, 1, maximum_table_columns) &&
        count == table.columns.size()) {
      const auto rows = children(values);
      if (rows.size() == count) {
        auto projected = table;
        projected.collection = collection->value;
        projected.key_type = table_key_types[key_type - table_key_constants.begin()];
        for (auto& column : projected.columns) column.field.clear();
        for (std::size_t index = 0; index < rows.size(); ++index) {
          const auto fields = children(rows[index]);
          if (!is(rows[index], "initializer_list") || fields.size() != 4 ||
              !is(fields.front(), "sizeof_expression") ||
              bytes(fields[3]) != "PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT") break;
          const auto field_name = counted_text(fields[1], fields[2]);
          if (!field_name) break;
          projected.columns[index].field = field_name->value;
        }
        if (valid_table(projected)) {
          table = std::move(projected);
          return;
        }
      }
    }
  } else if (name == "record_image" && item.node.kind == Kind::image && args.size() == 2) {
    if (const auto key = literal(args[1]); key && !key->value.empty() && valid_numeric_key(key->value)) {
      item.node.image_resource = key->value;
      return;
    }
  } else if (name == "plainroot_ui_date_picker_set_calendar_system_v1" &&
             item.node.kind == Kind::date_picker && args.size() == 2) {
    for (const auto calendar : {"gregorian", "islamic_civil", "hebrew"})
      if (bytes(args[1]) == calendar_constant(calendar)) {
        item.node.picker.calendar = calendar;
        return;
      }
  } else if (name == "plainroot_ui_time_picker_set_bounds_v1" &&
             item.node.kind == Kind::time_picker && args.size() == 3) {
    std::array<std::string, 2> limits;
    bool supported = true;
    for (std::size_t index = 0; index < limits.size(); ++index) {
      const auto argument = args[index + 1];
      if (bytes(argument) == "nullptr") continue;
      const auto initializer = binding(ref(field(argument, "argument"))).wall_time;
      const auto limit = bytes(argument).starts_with('&') ? wall_time(initializer) : std::nullopt;
      if (!limit) {
        supported = false;
        break;
      }
      limits[index] = *limit;
    }
    if (supported && (limits[0].empty() || item.node.value >= limits[0]) &&
        (limits[1].empty() || item.node.value <= limits[1])) {
      item.node.picker.minimum = std::move(limits[0]);
      item.node.picker.maximum = std::move(limits[1]);
      return;
    }
  } else if (name == "plainroot_ui_pagination_set_page_count_v1" && item.node.kind == Kind::pagination &&
             args.size() == 2 && integer(args[1], item.node.page_count, 0, UINT32_MAX)) {
    item.node.page_index = std::min(item.node.page_index, item.node.page_count > 0 ? item.node.page_count - 1 : 0);
    return;
  } else if (name == "plainroot_ui_pagination_set_page_v1" && item.node.kind == Kind::pagination &&
             args.size() == 2 && integer(args[1], item.node.page_index, 0,
                 item.node.page_count > 0 ? item.node.page_count - 1 : 0)) {
    return;
  } else if (name == "record_form_rule" && item.node.kind == Kind::form_field && args.size() == 4) {
    const auto message = literal(args[2]);
    const auto context = literal(args[3]);
    const auto child = binding(ref(args[1])).widget;
    if (message && context && valid_label(message->value) && item.children.size() == 1 &&
        item.children.front() == child && item.node.required_message.empty()) {
      item.node.required_message = message->value;
      issue(item, Issue::unmapped_text_metadata, range(args[3]), "validation context");
      return;
    }
  } else if (name == "record_page" && item.node.kind == Kind::view_switcher && args.size() == 3) {
    const auto key = literal(args[1]);
    const auto crossfade = number(args[2]);
    if (key && !key->value.empty() && valid_numeric_key(key->value) &&
        (crossfade == 0 || crossfade == 1)) {
      item.node.page_key = key->value;
      item.node.page_transition = crossfade == 1 ? "crossfade" : "";
      return;
    }
  } else if (name == "plainroot_ui_disclosure_set_expanded_v1" && item.node.kind == Kind::disclosure &&
             args.size() == 2 && (number(args[1]) == 0 || number(args[1]) == 1)) {
    item.node.expanded = number(args[1]) == 1;
    return;
  } else if (name == "plainroot_ui_disclosure_set_header_action_v1" && item.node.kind == Kind::disclosure &&
             args.size() == 2 && item.header_action == no_widget) {
    if (bytes(args[1]) == "nullptr") return;
    const auto child = binding(ref(args[1])).widget;
    if (child != no_widget && widgets_[child].node.kind == Kind::button) {
      if (widgets_[child].parent == no_widget) attach(target, args[1], at);
      if (widgets_[child].parent == target) {
        item.header_action = child;
        return;
      }
    }
  } else if (name == "plainroot_ui_scroll_area_set_content_size_v1" &&
             item.node.kind == Kind::scroll_area && args.size() == 3) {
    unsigned width = 0, height = 0;
    if (integer(args[1], width, 0, maximum_scroll_extent) &&
        integer(args[2], height, 0, maximum_scroll_extent) && (width == 0) == (height == 0)) {
      item.node.content_width = width;
      item.node.content_height = height;
      return;
    }
  } else if (name == "plainroot_ui_widget_destroy_subtree_v1") {
    return;
  }
  issue(item, Issue::unsupported_property, range(at), name);
}

void Reader::attach_selection_option(Widget& parent, TSNode expression, TSNode at) {
  const auto constructor = "plainroot_ui_" + std::string(selection_option_name(parent.node.kind)) + "_create_v1";
  const auto args = children(field(expression, "arguments"));
  const auto name = call(expression);
  const bool with_icon = parent.node.kind == Kind::button_group &&
      name == "plainroot_ui_button_group_option_create_v2";
  if ((!with_icon && name != constructor) || args.size() != (with_icon ? 6U : 5U) ||
      number(args.back()) != 0) {
    issue(parent, Issue::unsupported_property, range(at), "selection option");
    return;
  }
  const auto title = counted_text(args[1], args[2]);
  const auto value = selection_value(args[3]);
  const auto icon = with_icon ? bundled_icon(args[4]) : std::optional{std::string{}};
  auto& options = parent.node.selection.options;
  if (!title || !valid_label(title->value) || !value || !icon || options.size() == maximum_selection_options ||
      std::ranges::find(options, *value, &SelectionOption::value) != options.end()) {
    issue(parent, Issue::invalid_properties, range(expression), "selection option");
    return;
  }
  options.push_back({*value, title->value, *icon});
  if (title->translated) issue(parent, Issue::unmapped_text_metadata, range(args[1]), "context");
}

}  // namespace plainroot::designer::cpp
