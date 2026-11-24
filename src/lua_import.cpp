#include "lua_import.hpp"

#include "component_appearance.hpp"
#include "layout_choices.hpp"
#include "lua_literals.hpp"

#include <algorithm>
#include <charconv>
#include <set>

namespace plainroot::designer {
namespace {

using Type = LuaLiteral::Type;
using Issue = ImportIssueKind;

std::string_view scalar(const LuaLiteral* literal, Type type) {
  return literal && literal->type == type ? literal->text : std::string_view{};
}

std::optional<unsigned> unsigned_number(const LuaLiteral* literal) {
  const auto text = scalar(literal, Type::number);
  if (text.empty()) return std::nullopt;
  unsigned value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
  return value;
}

std::optional<Kind> import_kind(std::string_view type) {
  constexpr std::array kinds{Kind::label, Kind::button, Kind::paragraph, Kind::slot, Kind::toggle,
                             Kind::text_field, Kind::text_area, Kind::column, Kind::row, Kind::padding,
                             Kind::checkbox, Kind::card, Kind::callout, Kind::divider, Kind::scroll,
                             Kind::horizontal_scroll, Kind::scroll_area, Kind::grid, Kind::wrap,
                             Kind::adaptive_box, Kind::alignment, Kind::centered_row, Kind::overlay,
                             Kind::toolbar, Kind::split_pane, Kind::tabs, Kind::tab_page, Kind::view_switcher,
                             Kind::disclosure};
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

class ViewReader {
 public:
  ViewReader(std::string_view source, std::string_view path)
      : source_(source), report_{std::string(path), source_fingerprint(source), {}, {}} {}

  std::optional<ImportedView> read(const LuaLiteral& table) {
    const auto* root = table.field("root");
    if (unsigned_number(table.field("api_version")) != 1 || !root || root->type != Type::table)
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

  bool recover(const LuaLiteral& literal, NodeId parent, std::size_t depth) {
    if (document_.nodes.size() == maximum_nodes || depth > maximum_layout_depth) return false;
    const auto type = scalar(literal.field("type"), Type::string);
    const auto kind = import_kind(type);
    const auto placeholder = valid_label(type) ? "[" + std::string(type) + "]" : "[?]";
    const Node fallback{.id = document_.next_id++, .label = valid_label(placeholder) ? placeholder : "[?]",
                         .value = {}, .action = {}, .parent = parent};
    Node node = fallback;
    std::vector<ImportIssue> issues;
    const auto* children = literal.field("children");
    const auto* initial = kind && has_authored_pages(*kind) ? literal.field("initial_index") : nullptr;
    const auto initial_index = unsigned_number(initial);
    const auto* header = kind == Kind::disclosure ? literal.field("header_action_index") : nullptr;
    const auto header_index = unsigned_number(header);
    bool opaque = !kind;
    if (kind) {
      node.kind = *kind;
      const auto* container = find_node(document_, parent);
      if ((node.kind == Kind::tab_page && (!container || container->kind != Kind::tabs)) ||
          (node.kind == Kind::tabs && children && !std::ranges::all_of(children->fields, valid_tab_record)) ||
          (initial && (!initial_index || !children || *initial_index >= children->fields.size())) ||
          (header && (!header_index || !children || *header_index >= children->fields.size() ||
           scalar(children->fields[*header_index].field("type"), Type::string) != "button")) ||
          !recover_properties(literal, node, issues) ||
          ((child_limit(node.kind) == 1 || node.kind == Kind::split_pane) &&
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
    for (const auto& property : integer_properties) {
      if (!integer_property_applies(property, node.kind)) continue;
      if (const auto* field = get(property.key)) {
        const auto value = unsigned_number(field);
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
    switch (node.kind) {
      case Kind::label: case Kind::button: case Kind::toggle: case Kind::checkbox: {
        const auto* field = get("text");
        const auto text = message(field, issues);
        if (valid_label(text)) node.label = text;
        else if (node.kind != Kind::label || !literal.field("binding")) return false;
        break;
      }
      case Kind::paragraph:
        node.value = message(get("text"), issues);
        if (!valid_paragraph_text(node.value)) return false;
        break;
      case Kind::text_field: case Kind::text_area: {
        const auto* name = get("accessible_name");
        const auto label = message(name, issues);
        if (name && !valid_label(label)) return false;
        if (name) node.label = label;
        const auto* value = get("value");
        if (value && value->type != Type::string) return false;
        node.value = scalar(value, Type::string);
        if (node.value.size() > node.max_bytes || (node.kind == Kind::text_field &&
            node.value.find_first_of("\r\n\t") != std::string::npos)) return false;
        if (node.kind == Kind::text_area) {
          const auto* placeholder = get("placeholder");
          node.placeholder = message(placeholder, issues);
          if (placeholder && !node.placeholder.empty() && !valid_label(node.placeholder)) return false;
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
    if (node.kind == Kind::button) {
      node.action = scalar(get("action"), Type::string);
      if (!valid_action_id(node.action)) return false;
    } else if (is_boolean(node.kind)) {
      const auto* field = get("checked");
      if (!field || field->type != Type::boolean) return false;
      node.checked = field->text == "true";
    }
    if (has_authored_pages(node.kind)) (void)get("initial_index");
    if (node.kind == Kind::view_switcher) {
      node.page_key = scalar(get("page_binding"), Type::string);
      if (node.page_key.empty() || !valid_numeric_key(node.page_key)) return false;
    }
    if (node.kind == Kind::disclosure) {
      (void)get("header_action_index");
      if (const auto* expanded = get("expanded")) {
        if (expanded->type != Type::boolean) return false;
        node.expanded = expanded->text == "true";
      }
    }
    if (has_layout_name(node.kind)) {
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
        if (unsigned_number(flex) != expected)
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
    if (node.kind == Kind::slot) {
      const auto* flex = get("flex");
      if (unsigned_number(flex) != 1)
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
