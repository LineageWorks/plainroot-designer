#include "design_document.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <limits>
#include <set>
#include <utility>

namespace plainroot::designer {
namespace {

using Json = nlohmann::ordered_json;
constexpr std::size_t history_limit = 64;
constexpr int schema_version = 1;

constexpr std::array kinds{
    Kind::label, Kind::text_field, Kind::toggle, Kind::button, Kind::markdown};

bool valid_text(std::string_view value, std::size_t maximum, bool multiline) {
  return value.size() <= maximum && std::ranges::all_of(value, [=](unsigned char byte) {
    return byte >= 0x20 || (multiline && (byte == '\n' || byte == '\t'));
  });
}

std::optional<NodeId> read_id(const Json& value) {
  if (!value.is_number_integer() || value < 1 ||
      value > std::numeric_limits<NodeId>::max())
    return std::nullopt;
  return value.get<NodeId>();
}

void push_snapshot(std::vector<Document>& snapshots, const Document& document) {
  if (snapshots.size() == history_limit) snapshots.erase(snapshots.begin());
  snapshots.push_back(document);
}

}  // namespace

std::string_view kind_name(Kind kind) {
  switch (kind) {
    case Kind::label: return "label";
    case Kind::text_field: return "text_field";
    case Kind::toggle: return "switch";
    case Kind::button: return "button";
    case Kind::markdown: return "markdown";
  }
  return {};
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
  if (document.next_id <= 0 || document.nodes.size() > maximum_nodes) return false;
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
  }
  return true;
}

std::optional<Document> decode_document(std::string_view bytes) {
  if (bytes.empty() || bytes.size() > maximum_document_bytes) return std::nullopt;
  try {
    const auto root = Json::parse(bytes, [](int depth, Json::parse_event_t, Json&) {
      if (depth > 3) throw std::invalid_argument("unexpected design nesting");
      return true;
    });
    if (!root.is_object() || root.size() != 3 ||
        !root.at("version").is_number_integer() || root.at("version") != schema_version)
      return std::nullopt;
    const auto next_id = read_id(root.at("next_id"));
    const auto& nodes = root.at("nodes");
    if (!next_id || !nodes.is_array() || nodes.size() > maximum_nodes) return std::nullopt;

    Document document;
    document.next_id = *next_id;
    for (const auto& item : nodes) {
      if (!item.is_object() || item.size() != 6) return std::nullopt;
      const auto id = read_id(item.at("id"));
      const auto& name = item.at("kind").get_ref<const std::string&>();
      const auto kind = std::ranges::find(kinds, name, kind_name);
      if (!id || kind == kinds.end()) return std::nullopt;
      document.nodes.push_back({*id, *kind, item.at("label").get<std::string>(),
                                item.at("value").get<std::string>(),
                                item.at("action").get<std::string>(),
                                item.at("checked").get<bool>()});
    }
    if (valid_document(document)) return document;
  } catch (const Json::exception&) {
    return std::nullopt;
  } catch (const std::invalid_argument&) {
    return std::nullopt;
  }
  return std::nullopt;
}

std::optional<std::string> encode_document(const Document& document) {
  if (!valid_document(document)) return std::nullopt;
  Json nodes = Json::array();
  for (const auto& node : document.nodes) {
    nodes.push_back({{"id", node.id}, {"kind", kind_name(node.kind)},
                     {"label", node.label}, {"value", node.value},
                     {"action", node.action}, {"checked", node.checked}});
  }
  try {
    return Json{{"version", schema_version}, {"next_id", document.next_id},
                {"nodes", std::move(nodes)}}.dump(2) + '\n';
  } catch (const Json::type_error&) {
    return std::nullopt;
  }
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
