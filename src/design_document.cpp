#include "design_document.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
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
    Kind::row, Kind::column, Kind::padding, Kind::scroll, Kind::adaptive_grid, Kind::responsive};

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

void push_snapshot(std::vector<Document>& snapshots, const Document& document) {
  if (snapshots.size() == history_limit) snapshots.erase(snapshots.begin());
  snapshots.push_back(document);
}

bool applies(const LayoutProperty& property, Kind kind) {
  return (property.kinds & (1u << static_cast<unsigned>(kind))) != 0;
}

Json encode_layout(const Node& node) {
  Json properties = Json::object();
  for (const auto& property : layout_properties)
    if (applies(property, node.kind)) properties[property.key] = node.*property.value;
  return properties;
}

void decode_layout(Node& node, const Json& properties) {
  if (!properties.is_object()) throw std::invalid_argument("invalid layout properties");
  for (const auto& [key, value] : properties.items()) {
    const auto property = std::ranges::find(layout_properties, key, &LayoutProperty::key);
    if (property == layout_properties.end() || !applies(*property, node.kind))
      throw std::invalid_argument("unknown layout property");
    node.*property->value = unsigned_value(value, property->minimum, property->maximum);
  }
}

}  // namespace

std::string_view kind_name(Kind kind) {
  switch (kind) {
    case Kind::label: return "label";
    case Kind::text_field: return "text_field";
    case Kind::toggle: return "switch";
    case Kind::button: return "button";
    case Kind::markdown: return "markdown";
    case Kind::row: return "row";
    case Kind::column: return "column";
    case Kind::padding: return "padding";
    case Kind::scroll: return "scroll";
    case Kind::adaptive_grid: return "adaptive_grid";
    case Kind::responsive: return "responsive_view";
  }
  return {};
}

bool layout_property_applies(const LayoutProperty& property, Kind kind) {
  return !kind_name(kind).empty() && applies(property, kind);
}

std::size_t child_limit(Kind kind) {
  switch (kind) {
    case Kind::row:
    case Kind::column:
    case Kind::adaptive_grid: return maximum_nodes;
    case Kind::padding:
    case Kind::scroll: return 1;
    case Kind::responsive: return 2;
    default: return 0;
  }
}

bool is_layout(Kind kind) { return child_limit(kind) != 0; }

const Node* find_node(const Document& document, NodeId id) {
  const auto found = std::ranges::find(document.nodes, id, &Node::id);
  return found == document.nodes.end() ? nullptr : &*found;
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
  for (const auto& node : document.nodes) {
    if (node.id <= 0 || node.id >= document.next_id || !seen.insert(node.id).second ||
        kind_name(node.kind).empty() || !valid_label(node.label) ||
        !valid_text(node.value, maximum_value_bytes, node.kind == Kind::markdown))
      return false;
    if ((node.kind == Kind::button ? !valid_action_id(node.action) : !node.action.empty()) ||
        (node.checked && node.kind != Kind::toggle) ||
        (!node.value.empty() && node.kind != Kind::text_field && node.kind != Kind::markdown))
      return false;
    for (const auto& property : layout_properties) {
      const auto value = node.*property.value;
      if (applies(property, node.kind) ? value < property.minimum || value > property.maximum
                                       : value != Node{}.*property.value)
        return false;
    }
    NodeId parent = node.parent;
    for (std::size_t depth = 1; parent != 0; ++depth) {
      const auto* ancestor = find_node(document, parent);
      if (depth >= maximum_layout_depth || !ancestor || !is_layout(ancestor->kind)) return false;
      parent = ancestor->parent;
    }
    if (children_of(document, node.id).size() > child_limit(node.kind)) return false;
  }
  return true;
}

std::optional<Document> decode_document(std::string_view bytes) {
  if (bytes.empty() || bytes.size() > maximum_document_bytes) return std::nullopt;
  try {
    const auto root = Json::parse(bytes, [](int depth, Json::parse_event_t, Json&) {
      if (depth > 4) throw std::invalid_argument("unexpected design nesting");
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
      const auto& name = item.at("kind").get_ref<const std::string&>();
      const auto kind = std::ranges::find(kinds, name, kind_name);
      if (kind == kinds.end() || (legacy && is_layout(*kind))) return std::nullopt;
      Node node{id, *kind, item.at("label").get<std::string>(), item.at("value").get<std::string>(),
                item.at("action").get<std::string>(), item.at("checked").get<bool>()};
      if (!legacy) {
        node.parent = static_cast<NodeId>(unsigned_value(item.at("parent"), 0, maximum_id));
        decode_layout(node, item.at("properties"));
      }
      document.nodes.push_back(std::move(node));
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
                     {"parent", node.parent}, {"properties", encode_layout(node)}});
  }
  try {
    return Json{{"version", schema_version}, {"next_id", document.next_id},
                {"root", {{"kind", "column"}, {"spacing", document.root_spacing}}},
                {"nodes", std::move(nodes)}}.dump(2) + '\n';
  } catch (const Json::type_error&) {
    return std::nullopt;
  }
}

bool move_node(Document& document, NodeId id, NodeId parent, NodeId before) {
  const auto* source = find_node(document, id);
  const auto* target = find_node(document, before);
  if (!source || (before && (!target || target->parent != parent || before == id))) return false;
  const auto siblings = children_of(document, source->parent);
  const auto next = std::ranges::find(siblings, source) + 1;
  if (parent == source->parent && before == (next == siblings.end() ? 0 : (*next)->id)) return false;
  auto candidate = document;
  auto moved = *source;
  moved.parent = parent;
  std::erase_if(candidate.nodes, [id](const Node& node) { return node.id == id; });
  const auto position = std::ranges::find(candidate.nodes, before, &Node::id);
  candidate.nodes.insert(position, std::move(moved));
  if (!valid_document(candidate)) return false;
  document = std::move(candidate);
  return true;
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
}

void History::reset(Document document) {
  document_ = std::move(document);
  undo_.clear();
  redo_.clear();
}

bool History::commit(Document document) {
  if (document == document_ || !valid_document(document)) return false;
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
