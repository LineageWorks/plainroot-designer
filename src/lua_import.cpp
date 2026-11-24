#include "lua_import.hpp"

#include "component_appearance.hpp"
#include "layout_choices.hpp"
#include "picker_properties.hpp"
#include "rich_text_properties.hpp"
#include "lua_literals.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <set>

namespace plainroot::designer {
namespace {

using Type = LuaLiteral::Type;
using Issue = ImportIssueKind;

std::string_view scalar(const LuaLiteral* literal, Type type) {
  return literal && literal->type == type ? literal->text : std::string_view{};
}

template<class Integer = unsigned>
std::optional<Integer> integer_number(const LuaLiteral* literal) {
  const auto text = scalar(literal, Type::number);
  if (text.empty()) return std::nullopt;
  Integer value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
  return value;
}

std::optional<Kind> import_kind(std::string_view type) {
  constexpr std::array kinds{Kind::label, Kind::button, Kind::paragraph, Kind::code_block, Kind::slot, Kind::toggle,
                             Kind::icon_button, Kind::toggle_icon_button, Kind::fab, Kind::extended_fab,
                             Kind::split_button, Kind::form_field, Kind::pagination, Kind::carousel,
                             Kind::assist_chip, Kind::filter_chip, Kind::suggestion_chip, Kind::input_chip,
                             Kind::date_picker, Kind::time_picker, Kind::link, Kind::rich_text, Kind::image, Kind::icon,
                             Kind::list, Kind::list_item, Kind::table, Kind::repeat, Kind::row_selection,
                             Kind::progress_indicator,
                             Kind::text_field, Kind::text_area, Kind::search_field, Kind::password_field,
                             Kind::column, Kind::row, Kind::padding,
                             Kind::checkbox, Kind::card, Kind::callout, Kind::divider, Kind::scroll,
                             Kind::horizontal_scroll, Kind::scroll_area, Kind::grid, Kind::wrap,
                             Kind::adaptive_box, Kind::alignment, Kind::centered_row, Kind::overlay,
                             Kind::toolbar, Kind::split_pane, Kind::tabs, Kind::tab_page, Kind::view_switcher,
                             Kind::disclosure, Kind::dropdown, Kind::radio_group, Kind::list_box,
                             Kind::button_group, Kind::navigation_drawer};
  for (const auto kind : kinds)
    if (type == kind_name(kind)) return kind;
  return std::nullopt;
}

bool valid_tab_record(const LuaLiteral& page) {
  if (scalar(page.field("type"), Type::string) != kind_name(Kind::tab_page)) return false;
  const auto* title = page.field("label");
  const auto* children = page.field("children");
  if (title && title->type == Type::table) title = title->field("message");
  return valid_label(scalar(title, Type::string)) && children && children->type == Type::table &&
      children->fields.size() == 1 && children->fields.front().key.empty();
}

bool keyed_row_action(const LuaLiteral* arguments) {
  if (!arguments || arguments->type != Type::table || arguments->fields.size() != 1) return false;
  const auto* item = arguments->field("item_key");
  return item && item->type == Type::table && item->fields.size() == 1 &&
      scalar(item->field("key"), Type::boolean) == "true";
}

class ViewReader {
 public:
  ViewReader(std::string_view source, std::string_view path)
      : source_(source), report_{std::string(path), source_fingerprint(source), {}, {}} {}

  std::optional<ImportedView> read(const LuaLiteral& table) {
    const auto* root = table.field("root");
    if (integer_number(table.field("api_version")) != 1 || !root || root->type != Type::table)
      return std::nullopt;
    for (const auto& field : table.fields)
      if (field.key != "api_version" && field.key != "root")
        issue(report_.issues, Issue::unsupported_view_field, field.range, field.key);
    if (!recover(*root, 0, 1) || !encode_document(document_)) return std::nullopt;
    return ImportedView{std::move(document_), std::move(report_)};
  }

 private:
  static void issue(std::vector<ImportIssue>& issues, Issue kind, SourceRange range,
                    std::string_view field = {}) {
    issues.push_back({kind, range, std::string(field)});
  }

  static std::string_view message(const LuaLiteral* field, std::vector<ImportIssue>& issues) {
    if (!field || field->type != Type::table) return scalar(field, Type::string);
    for (const auto& member : field->fields)
      if (member.key != "message")
        issue(issues, Issue::unmapped_text_metadata, member.range, member.key);
    return scalar(field->field("message"), Type::string);
  }

  static bool only_keys(const LuaLiteral& literal, std::initializer_list<std::string_view> keys) {
    return literal.type == Type::table && std::ranges::all_of(literal.fields, [&](const LuaLiteral& field) {
      return std::ranges::find(keys, field.key) != keys.end();
    });
  }

  static bool read_enabled(const LuaLiteral& literal, Node& node) {
    const auto* field = literal.field("enabled");
    if (!field) return true;
    if (field->type != Type::boolean) return false;
    node.disabled = field->text == "false";
    return true;
  }

  NodeId append_chrome(const LuaLiteral& literal, Node node, std::vector<ImportIssue> issues, std::size_t depth) {
    if (document_.nodes.size() == maximum_nodes || depth > maximum_layout_depth || !valid_label(node.label)) return 0;
    node.id = document_.next_id++;
    const auto bytes = source_.substr(literal.range.start, literal.range.end - literal.range.start);
    report_.nodes.push_back({node.id, issues.empty() ? Recovery::complete : Recovery::partial,
        literal.range, node.label, source_fingerprint(bytes), std::move(issues)});
    document_.nodes.push_back(std::move(node));
    return document_.nodes.back().id;
  }

  bool recover_entries(const LuaLiteral* entries, NodeId parent, std::size_t depth, std::size_t levels) {
    if (levels == 0 || !entries || entries->type != Type::table) return false;
    for (const auto& entry : entries->fields) {
      if (!entry.key.empty()) return false;
      const auto type = scalar(entry.field("type"), Type::string);
      Node node{};
      node.parent = parent;
      std::vector<ImportIssue> issues;
      if (type == "separator") {
        if (!only_keys(entry, {"type"})) return false;
        node.kind = Kind::menu_separator;
        node.label = "Menu separator";
      } else if (type == "item") {
        if (!only_keys(entry, {"type", "label", "action", "enabled"}) || !read_enabled(entry, node)) return false;
        node.kind = Kind::menu_item;
        node.label = message(entry.field("label"), issues);
        node.action = scalar(entry.field("action"), Type::string);
        if (!valid_action_id(node.action)) return false;
      } else if (type == "submenu") {
        if (!only_keys(entry, {"type", "label", "items", "enabled"}) || !read_enabled(entry, node)) return false;
        node.kind = Kind::submenu;
        node.label = message(entry.field("label"), issues);
      } else return false;
      const auto id = append_chrome(entry, std::move(node), std::move(issues), depth);
      if (!id || (type == "submenu" && !recover_entries(entry.field("items"), id, depth + 1, levels - 1)))
        return false;
    }
    return true;
  }

  bool recover_chrome(const LuaLiteral& literal, std::string_view type, NodeId parent, std::size_t depth) {
    Node node{};
    node.parent = parent;
    node.kind = type == "app_bar" ? Kind::app_bar : Kind::menu_button;
    const auto* container = find_node(document_, parent);
    if ((container && (!accepts_child(container->kind, node.kind) || container->kind == Kind::app_bar)) ||
        containing_repeat(document_, node)) return false;
    std::vector<ImportIssue> issues;
    if (const auto* flex = literal.field("flex")) {
      const auto value = integer_number(flex);
      if (!value || *value > maximum_flex_weight) return false;
      node.flex = *value;
    }
    if (node.kind == Kind::menu_button) {
      if (!only_keys(literal, {"type", "text", "items", "icon", "flex"})) return false;
      node.label = message(literal.field("text"), issues);
      if (const auto* icon = literal.field("icon")) {
        node.icon = scalar(icon, Type::string);
        if (!bundled_icon_id(node.icon)) return false;
      }
      const auto id = append_chrome(literal, std::move(node), std::move(issues), depth);
      return id && recover_entries(literal.field("items"), id, depth + 1, maximum_menu_levels);
    }
    if (!only_keys(literal, {"type", "title", "leading", "actions", "flex"})) return false;
    node.label = message(literal.field("title"), issues);
    const auto position = document_.nodes.size();
    const auto id = append_chrome(literal, std::move(node), std::move(issues), depth);
    if (!id) return false;
    std::set<std::uint32_t> ids;
    const auto recover_action = [&](const LuaLiteral& source, bool leading) {
      if (!source.key.empty() && (!leading || source.key != "leading")) return false;
      if (!only_keys(source, {"id", "label", "icon", "enabled", "action", "menu"})) return false;
      const auto original = integer_number<std::uint32_t>(source.field("id"));
      const auto* menu = source.field("menu");
      if (!original || !*original || !ids.insert(*original).second ||
          (menu != nullptr) == (source.field("action") != nullptr)) return false;
      Node action{};
      action.kind = menu ? Kind::menu_button : Kind::app_bar_action;
      action.parent = id;
      std::vector<ImportIssue> diagnostics;
      action.label = message(source.field("label"), diagnostics);
      action.icon = scalar(source.field("icon"), Type::string);
      action.action = scalar(source.field("action"), Type::string);
      if (!bundled_icon_id(action.icon) || (!menu && !valid_action_id(action.action)) ||
          !read_enabled(source, action)) return false;
      const auto action_id = append_chrome(source, std::move(action), std::move(diagnostics), depth + 1);
      if (!action_id) return false;
      if (leading) document_.nodes[position].header_action = action_id;
      return !menu || recover_entries(menu, action_id, depth + 2, maximum_menu_levels);
    };
    if (const auto* leading = literal.field("leading"); leading && !recover_action(*leading, true)) return false;
    if (const auto* actions = literal.field("actions")) {
      if (actions->type != Type::table || actions->fields.size() > 2 ||
          !std::ranges::all_of(actions->fields, [&](const auto& action) { return recover_action(action, false); }))
        return false;
    }
    return true;
  }

  bool recover(const LuaLiteral& literal, NodeId parent, std::size_t depth) {
    if (document_.nodes.size() == maximum_nodes || depth > maximum_layout_depth) return false;
    const auto type = scalar(literal.field("type"), Type::string);
    if (type == "app_bar" || type == "menu_button") {
      const auto previous_size = document_.nodes.size();
      const auto previous_id = document_.next_id;
      const auto previous_reports = report_.nodes.size();
      if (recover_chrome(literal, type, parent, depth)) return true;
      document_.nodes.resize(previous_size);
      document_.next_id = previous_id;
      report_.nodes.resize(previous_reports);
    }
    const auto kind = import_kind(type);
    const auto* children = literal.field("children");
    if (parent && kind == Kind::column && source_.starts_with("-- Generated by Plainroot Designer.") &&
        integer_number(literal.field("spacing")) == 4 && children && children->type == Type::table &&
        children->fields.size() == 2 && literal.fields.size() == (literal.field("flex") ? 4 : 3)) {
      const auto& caption = children->fields.front();
      const auto& control = children->fields.back();
      const auto control_kind = import_kind(scalar(control.field("type"), Type::string));
      std::vector<ImportIssue> ignored;
      if (control_kind && (has_selection_options(*control_kind) || is_field_variant(*control_kind)) &&
          caption.fields.size() == 2 &&
          scalar(caption.field("type"), Type::string) == "label" &&
          integer_number(literal.field("flex")) == integer_number(control.field("flex")) &&
          message(caption.field("text"), ignored) == message(control.field("accessible_name"), ignored))
        return recover(control, parent, depth);
    }
    const auto placeholder = valid_label(type) ? "[" + std::string(type) + "]" : "[?]";
    const auto* container = find_node(document_, parent);
    const bool in_list = container && container->kind == Kind::list;
    const Node fallback{.id = document_.next_id++, .kind = in_list ? Kind::list_item : Kind::label,
                         .label = valid_label(placeholder) ? placeholder : "[?]",
                         .value = {}, .action = {}, .parent = parent};
    Node node = fallback;
    std::vector<ImportIssue> issues;
    const auto* initial = kind && has_authored_pages(*kind) ? literal.field("initial_index") : nullptr;
    const auto initial_index = integer_number(initial);
    const auto* header = kind == Kind::disclosure ? literal.field("header_action_index") : nullptr;
    const auto header_index = integer_number(header);
    bool opaque = !kind;
    if (kind) {
      node.kind = *kind;
      const auto* scope = containing_repeat(document_, node);
      if ((node.kind == Kind::tab_page && (!container || container->kind != Kind::tabs)) ||
          (in_list != (node.kind == Kind::list_item)) ||
          (scope && !supports_repeat_content(node.kind)) ||
          (!scope && node.kind == Kind::row_selection) ||
          (node.kind == Kind::tabs && children && !std::ranges::all_of(children->fields, valid_tab_record)) ||
          (initial && (!initial_index || !children || *initial_index >= children->fields.size())) ||
          (header && (!header_index || !children || *header_index >= children->fields.size() ||
           scalar(children->fields[*header_index].field("type"), Type::string) != "button")) ||
          !recover_properties(literal, node, issues) ||
          (!scope && !node.model_field.empty()) ||
          (node.kind == Kind::form_field && !valid_form_child(literal, children)) ||
          (((child_limit(node.kind) == 1 && node.kind != Kind::repeat) || node.kind == Kind::split_pane) &&
           (!children || children->fields.size() != child_limit(node.kind))) ||
          (is_layout(node.kind) && children &&
           (children->type != Type::table || children->fields.size() > child_limit(node.kind) ||
            std::ranges::any_of(children->fields, [](const auto& child) { return !child.key.empty(); })))) {
        issue(issues, Issue::invalid_properties, literal.range);
        opaque = true;
      }
    } else {
      issue(issues, Issue::unsupported_widget, literal.range, type);
    }
    if (opaque) node = fallback;
    const auto recovery = opaque ? Recovery::opaque : issues.empty() ? Recovery::complete : Recovery::partial;
    const auto bytes = source_.substr(literal.range.start, literal.range.end - literal.range.start);
    report_.nodes.push_back({node.id, recovery, literal.range, node.label,
        source_fingerprint(bytes), std::move(issues)});
    const auto position = document_.nodes.size();
    document_.nodes.push_back(std::move(node));
    if (!opaque && *kind == Kind::repeat)
      return recover(*literal.field("template"), document_.nodes.back().id, depth + 1);
    if (!opaque && is_layout(*kind) && children) {
      const auto id = document_.nodes.back().id;
      for (std::size_t index = 0; index < children->fields.size(); ++index) {
        if (initial_index == index) document_.nodes[position].initial_page = document_.next_id;
        const auto child_position = document_.nodes.size();
        if (!recover(children->fields[index], id, depth + 1)) return false;
        if (header_index == index) {
          const auto& child = document_.nodes[child_position];
          if (child.kind == Kind::button) {
            document_.nodes[position].header_action = child.id;
          } else {
            auto& report = report_.nodes[position];
            report.recovery = Recovery::partial;
            issue(report.issues, Issue::invalid_properties, header->range, "header action");
          }
        }
      }
    }
    return true;
  }

  bool valid_form_child(const LuaLiteral& form, const LuaLiteral* children) {
    if (!children || children->type != Type::table || children->fields.size() != 1) return false;
    const auto& child = children->fields.front();
    const auto kind = import_kind(scalar(child.field("type"), Type::string));
    const auto binding = scalar(form.field("binding"), Type::string);
    if (!kind || !accepts_child(Kind::form_field, *kind) || binding.empty() ||
        scalar(child.field("binding"), Type::string) != binding || child.field("state_key")) return false;
    Node input{};
    input.kind = *kind;
    std::vector<ImportIssue> diagnostics;
    return recover_properties(child, input, diagnostics);
  }

  bool recover_properties(const LuaLiteral& literal, Node& node, std::vector<ImportIssue>& issues) {
    std::set<std::string_view> handled{"type"};
    const auto get = [&](std::string_view name) {
      handled.insert(name);
      return literal.field(name);
    };
    if (is_layout(node.kind)) {
      (void)get("children");
      node.label = kind_name(node.kind);
      if (node.kind == Kind::row || node.kind == Kind::column) node.spacing = 0;
    }
    if (node.kind == Kind::repeat) {
      if (!get("template") || literal.field("template")->type != Type::table || literal.field("children"))
        return false;
      node.repeat.collection = scalar(get("collection"), Type::string);
      if (node.repeat.collection.empty() || !valid_numeric_key(node.repeat.collection)) return false;
      if (const auto* key = get("key_type")) node.repeat.key_type = scalar(key, Type::string);
      else issue(issues, Issue::unsupported_property, literal.range, "collection key type");
      if (std::ranges::find(table_key_types, node.repeat.key_type) == table_key_types.end()) return false;
    }
    if (node.kind == Kind::form_field) {
      node.label = message(get("label"), issues);
      node.form_description = message(get("description"), issues);
      (void)get("binding");
      if (!valid_label(node.label) || !valid_form_description(node.form_description)) return false;
      if (const auto* rules = get("rules")) {
        if (rules->type != Type::table || rules->fields.size() > 1) return false;
        if (!rules->fields.empty()) {
          const auto& rule = rules->fields.front();
          if (!rule.key.empty() || rule.type != Type::table || rule.fields.size() != 2 ||
              scalar(rule.field("type"), Type::string) != "required") return false;
          node.required_message = message(rule.field("message"), issues);
          if (!valid_label(node.required_message)) return false;
        }
      }
    }
    for (const auto& property : integer_properties) {
      if (!integer_property_applies(property, node.kind) || property.value == &Node::progress_percent) continue;
      if (const auto* field = get(property.key)) {
        const auto value = integer_number(field);
        if (!value || *value < property.minimum || *value > property.maximum) return false;
        node.*property.value = *value;
      } else if (property.value == &Node::padding) {
        return false;
      } else if (property.value == &Node::max_bytes) {
        issue(issues, Issue::reduced_limit, literal.range, property.key);
      }
    }
    for (const auto& property : layout_choices) {
      if (property.kind != node.kind) continue;
      if (const auto* field = get(property.key))
        if (!property.set_token(node, scalar(field, Type::string))) return false;
    }
    if (has_selection_options(node.kind)) {
      const bool drawer = node.kind == Kind::navigation_drawer;
      if (drawer) {
        if (const auto* compact = get("compact")) {
          if (compact->type != Type::boolean) return false;
          node.selection.compact = compact->text == "true";
        }
      }
      const auto title = message(get("accessible_name"), issues);
      const auto initial = integer_number<std::int32_t>(get("value"));
      const auto* options = get("options");
      if (!valid_label(title) || !initial || !options || options->type != Type::table ||
          options->fields.empty() || options->fields.size() > maximum_selection_options)
        return false;
      node.label = title;
      node.selection.initial = *initial;
      for (const auto& entry : options->fields) {
        const auto* icon = entry.field("icon");
        if (!entry.key.empty() || entry.type != Type::table || entry.fields.size() != 2U + (icon != nullptr) + drawer)
          return false;
        const auto icon_name = scalar(icon, Type::string);
        if (icon && (!supports_option_icons(node.kind) || icon_name.empty())) return false;
        auto route = scalar(entry.field("action"), Type::string);
        if (drawer) {
          if (!route.starts_with("route.")) return false;
          route.remove_prefix(std::string_view("route.").size());
        }
        const auto value = integer_number<std::int32_t>(entry.field("value"));
        const auto label = message(entry.field("label"), issues);
        if (!value || !valid_label(label)) return false;
        node.selection.options.push_back({*value, std::string(label), std::string(icon_name), std::string(route)});
      }
      if (!valid_selection(node.kind, node.selection)) return false;
      if (node.kind == Kind::dropdown)
        if (const auto* placeholder = get("placeholder"); placeholder && message(placeholder, issues) != title)
          issue(issues, Issue::unsupported_property, placeholder->range, "placeholder");
    }
    switch (node.kind) {
      case Kind::label: case Kind::button: case Kind::split_button: case Kind::toggle: case Kind::checkbox:
      case Kind::row_selection:
      case Kind::assist_chip: case Kind::filter_chip: case Kind::suggestion_chip: case Kind::input_chip:
      case Kind::icon_button: case Kind::toggle_icon_button: case Kind::fab: case Kind::extended_fab: {
        const auto* field = get("text");
        if ((node.kind == Kind::label || node.kind == Kind::button) && field && field->type == Type::table &&
            field->fields.size() == 1 && field->field("item")) {
          node.model_field = scalar(field->field("item"), Type::string);
          if (node.model_field.empty() || !valid_numeric_key(node.model_field)) return false;
          node.label = node.model_field;
          break;
        }
        const auto text = message(field, issues);
        if (valid_label(text)) node.label = text;
        else if (node.kind != Kind::label || !literal.field("binding")) return false;
        break;
      }
      case Kind::paragraph:
        node.value = message(get("text"), issues);
        if (!valid_paragraph_text(node.value)) return false;
        break;
      case Kind::link:
        node.label = message(get("text"), issues);
        node.action = scalar(get("action"), Type::string);
        if (!valid_label(node.label) || !valid_action_id(node.action)) return false;
        break;
      case Kind::table: {
        node.label = message(get("accessible_name"), issues);
        if (!valid_label(node.label)) return false;
        node.table.collection = scalar(get("collection"), Type::string);
        const auto* key_type = get("key_type");
        if (key_type) node.table.key_type = scalar(key_type, Type::string);
        else issue(issues, Issue::unsupported_property, literal.range, "collection key type");
        const auto* columns = get("columns");
        if (!columns || columns->type != Type::table || columns->fields.size() > maximum_table_columns)
          return false;
        for (const auto& record : columns->fields) {
          if (!record.key.empty() || record.type != Type::table) return false;
          const auto* weight = record.field("width_weight");
          const auto number = weight ? integer_number(weight) : std::optional<unsigned>{1};
          if (!number || *number > 100 || record.fields.size() != (weight ? 3U : 2U)) return false;
          node.table.columns.push_back({std::string(scalar(record.field("field"), Type::string)),
              std::string(message(record.field("header"), issues)), *number});
        }
        if (!valid_table(node.table)) return false;
        break;
      }
      case Kind::image:
      case Kind::icon: {
        if (const auto* decorative = get("decorative")) {
          if (decorative->type != Type::boolean) return false;
          node.decorative = decorative->text == "true";
        }
        const auto* name = get("accessible_name");
        if (node.decorative) {
          if (name) return false;
          node.label = kind_name(node.kind);
        } else {
          node.label = message(name, issues);
          if (!valid_label(node.label)) return false;
        }
        if (node.kind == Kind::image) {
          node.image_resource = scalar(get("resource"), Type::string);
          if (node.image_width == 0 || node.image_height == 0 ||
              node.image_resource.empty() || !valid_numeric_key(node.image_resource)) return false;
        }
        break;
      }
      case Kind::rich_text: {
        if (const auto* name = get("accessible_name")) {
          node.label = message(name, issues);
          if (!valid_label(node.label)) return false;
        }
        const auto* spans = get("spans");
        if (!spans || spans->type != Type::table || spans->fields.empty() ||
            spans->fields.size() > maximum_rich_spans) return false;
        for (const auto& entry : spans->fields) {
          if (!entry.key.empty() || entry.type != Type::table) return false;
          RichSpan span{std::string(scalar(entry.field("id"), Type::string)),
                        std::string(message(entry.field("text"), issues))};
          if (const auto* style = entry.field("style")) {
            if (style->type != Type::string || style->text.empty()) return false;
            if (style->text != "plain") span.style = style->text;
          }
          if (const auto* action = entry.field("action")) {
            span.action = scalar(action, Type::string);
            if (!valid_action_id(span.action)) return false;
          }
          if (entry.fields.size() != 2U + (entry.field("style") != nullptr) +
                                         (entry.field("action") != nullptr)) return false;
          node.spans.push_back(std::move(span));
        }
        if (!valid_rich_spans(node.spans)) return false;
        break;
      }
      case Kind::code_block: {
        node.label = message(get("accessible_name"), issues);
        node.value = scalar(get("text"), Type::string);
        if (!valid_label(node.label) || !valid_paragraph_text(node.value)) return false;
        break;
      }
      case Kind::progress_indicator: {
        node.label = message(get("accessible_name"), issues);
        node.progress_key = scalar(get("binding"), Type::string);
        const auto value = scalar(get("value"), Type::number);
        if (value.empty()) return false;
        double fraction = 0;
        const auto parsed = std::from_chars(value.data(), value.data() + value.size(), fraction);
        if (!valid_label(node.label) || node.progress_key.empty() || !valid_numeric_key(node.progress_key) ||
            parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() ||
            !std::isfinite(fraction) || fraction < 0 || fraction > 1) return false;
        const double percent = fraction * 100.0;
        if (std::abs(percent - std::round(percent)) > 1e-7) return false;
        node.progress_percent = static_cast<unsigned>(std::round(percent));
        if (const auto* indeterminate = get("indeterminate")) {
          if (indeterminate->type != Type::boolean) return false;
          node.indeterminate = indeterminate->text == "true";
        }
        break;
      }
      case Kind::date_picker:
      case Kind::time_picker: {
        auto& picker = node.picker;
        const auto load_string = [&](std::string_view key, std::string& destination) {
          if (const auto* field = get(key)) {
            if (field->type != Type::string || field->text.empty()) return false;
            destination = field->text;
          }
          return true;
        };
        node.label = message(get("accessible_name"), issues);
        if (!valid_label(node.label) || !load_string("binding", picker.binding) ||
            picker.binding.empty() || !load_string("value", node.value))
          return false;
        for (const auto& property : picker_range_properties)
          if (!load_string(property.key, picker.*property.value)) return false;
        if (node.kind == Kind::date_picker) {
          if (!load_string("today", picker.today) || !load_string("calendar", picker.calendar))
            return false;
          if (const auto* field = get("first_weekday")) {
            picker.first_weekday = integer_number(field);
            if (!picker.first_weekday) return false;
          }
        } else {
          if (!load_string("mode", picker.mode)) return false;
          if (const auto* field = get("hour_cycle")) {
            const auto hours = integer_number(field);
            if (!hours) return false;
            picker.hour_cycle = *hours;
          }
          for (const auto& property : time_picker_labels) {
            if (const auto* field = get(property.key)) {
              auto label = message(field, issues);
              if (!valid_label(label)) return false;
              picker.*property.value = std::move(label);
            }
          }
        }
        if (!valid_picker(node)) return false;
        break;
      }
      case Kind::text_field: case Kind::text_area: case Kind::search_field: case Kind::password_field: {
        const auto* name = get("accessible_name");
        const auto label = message(name, issues);
        if (name && !valid_label(label)) return false;
        if (name) node.label = label;
        const auto* value = get("value");
        if (node.kind == Kind::password_field) {
          if (value) issue(issues, Issue::unsupported_property, value->range, "password initial value");
        } else {
          if (value && value->type != Type::string) return false;
          node.value = scalar(value, Type::string);
        }
        if (node.value.size() > node.max_bytes || (node.kind != Kind::text_area &&
            node.value.find_first_of("\r\n\t") != std::string::npos)) return false;
        if (node.kind == Kind::text_field) {
          const auto* limit = get("max_bytes");
          if (limit && integer_number(limit) != maximum_value_bytes)
            issue(issues, Issue::reduced_limit, limit->range, "max_bytes");
        }
        if (has_placeholder(node.kind)) {
          const auto* placeholder = get("placeholder");
          node.placeholder = message(placeholder, issues);
          if (placeholder && !node.placeholder.empty() && !valid_label(node.placeholder)) return false;
        }
        if (is_field_variant(node.kind)) {
          if (!name) return false;
          if (const auto* command = get("submit_action")) {
            node.action = scalar(command, Type::string);
            if (!valid_action_id(node.action)) return false;
          }
        }
        break;
      }
      case Kind::slot:
        node.value = scalar(get("id"), Type::string);
        if (node.value.empty() || !valid_numeric_key(node.value) || !slots_.insert(node.value).second)
          return false;
        node.label = node.value;
        break;
      default: break;
    }
    if (supports_icon(node.kind)) {
      if (const auto* icon = get("icon")) {
        node.icon = scalar(icon, Type::string);
        if (bundled_icon_id(node.icon) == 0) return false;
      } else if (node.kind != Kind::extended_fab) return false;
    }
    if (node.kind == Kind::row_selection) {
      node.action = scalar(get("action"), Type::string);
      const auto* checked = get("checked");
      if (!checked || checked->type != Type::table || checked->fields.size() != 1) return false;
      node.model_field = scalar(checked->field("item"), Type::string);
      if (!valid_action_id(node.action) || !valid_numeric_key(node.model_field) ||
          node.model_field.empty() || !keyed_row_action(get("arguments"))) return false;
    } else if (is_action_button(node.kind)) {
      node.action = scalar(get("action"), Type::string);
      if (!valid_action_id(node.action)) return false;
      if (node.kind == Kind::button && containing_repeat(document_, node) &&
          !keyed_row_action(get("arguments")))
        issue(issues, Issue::unsupported_property, literal.range, "keyed row action arguments");
      if (node.kind == Kind::split_button) {
        node.secondary_action = scalar(get("secondary_action"), Type::string);
        if (!valid_action_id(node.secondary_action) || node.secondary_action == node.action) return false;
      }
    } else if (is_boolean(node.kind)) {
      const auto* field = get("checked");
      if (!field || field->type != Type::boolean) return false;
      node.checked = field->text == "true";
      if (node.kind == Kind::filter_chip) {
        if (const auto* indicator = get("show_selection_indicator")) {
          if (indicator->type != Type::boolean) return false;
          node.hide_selection_indicator = indicator->text == "false";
        }
      }
    }
    if (has_authored_pages(node.kind)) (void)get("initial_index");
    if (has_page_binding(node.kind)) {
      node.page_key = scalar(get("page_binding"), Type::string);
      if (node.page_key.empty() || !valid_numeric_key(node.page_key)) return false;
    }
    if (is_paged_widget(node.kind)) {
      node.label = message(get("accessible_name"), issues);
      node.previous_label = message(get("previous_label"), issues);
      node.next_label = message(get("next_label"), issues);
      if (!valid_label(node.label) || !valid_label(node.previous_label) || !valid_label(node.next_label) ||
          (node.kind == Kind::pagination && node.page_index != 0 && node.page_index >= node.page_count)) return false;
    }
    if (node.kind == Kind::disclosure) {
      (void)get("header_action_index");
      if (const auto* expanded = get("expanded")) {
        if (expanded->type != Type::boolean) return false;
        node.expanded = expanded->text == "true";
      }
    }
    if (has_layout_name(node.kind) && node.kind != Kind::form_field && node.kind != Kind::carousel) {
      const bool titled = node.kind == Kind::tab_page || node.kind == Kind::disclosure;
      if (const auto* name = get(titled ? "label" : "accessible_name")) {
        const auto text = message(name, issues);
        if (!valid_label(text)) return false;
        node.label = text;
      } else if (node.kind == Kind::toolbar || titled) {
        return false;
      }
    }
    if (is_scroll_area(node.kind)) {
      if ((node.content_width == 0) != (node.content_height == 0)) return false;
      if (const auto* flex = get("flex")) {
        const unsigned expected = node.kind == Kind::scroll ? 1 : 0;
        if (integer_number(flex) != expected)
          issue(issues, Issue::unsupported_property, flex->range, "flex");
      }
    }
    const auto property = appearance_key(node.kind);
    if (!property.empty()) {
      if (const auto* field = get(property)) {
        node.appearance = scalar(field, Type::string);
        if (!appearance_option(node)) return false;
      }
    }
    if (supports_tooltip(node.kind)) {
      if (const auto* tooltip = get("tooltip")) {
        if (tooltip->type != Type::table || tooltip->fields.size() != 1U + (tooltip->field("supporting_text") != nullptr))
          return false;
        node.tooltip.text = message(tooltip->field("text"), issues);
        if (const auto* detail = tooltip->field("supporting_text")) {
          node.tooltip.supporting_text = message(detail, issues);
          if (node.tooltip.supporting_text.empty()) return false;
        }
        if (node.tooltip.text.empty() || !valid_tooltip(node.tooltip)) return false;
      }
    }
    if (supports_badge(node.kind)) {
      if (const auto* badge = get("badge")) {
        if (badge->type != Type::table || badge->fields.size() != 1U + (badge->field("label") != nullptr))
          return false;
        node.badge.description = message(badge->field("description"), issues);
        if (const auto* label = badge->field("label")) {
          node.badge.label = message(label, issues);
          if (node.badge.label.empty()) return false;
        }
        if (node.badge.description.empty() || !valid_badge(node.badge)) return false;
      }
    }
    if (node.kind == Kind::slot) {
      const auto* flex = get("flex");
      if (integer_number(flex) != 1)
        issue(issues, Issue::slot_flex, flex ? flex->range : literal.range, "flex");
    }
    for (const auto& field : literal.fields)
      if (!handled.contains(field.key)) issue(issues, Issue::unsupported_property, field.range, field.key);
    return true;
  }

  std::string_view source_;
  ImportReport report_;
  Document document_;
  std::set<std::string, std::less<>> slots_;
};

}  // namespace

std::optional<ImportedView> import_lua_view(std::string_view source, std::string_view path) {
  const auto parsed = parse_lua_literals(source);
  if (!parsed) return std::nullopt;
  return ViewReader(source, path).read(*parsed);
}

}  // namespace plainroot::designer
