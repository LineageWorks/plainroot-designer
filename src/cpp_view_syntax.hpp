#pragma once

#include "source_import.hpp"

#include <tree_sitter/api.h>

#include <algorithm>
#include <string_view>

namespace plainroot::designer::cpp {

inline bool is(TSNode node, std::string_view kind) {
  return !ts_node_is_null(node) && ts_node_type(node) == kind;
}

template <std::size_t Size>
TSNode field(TSNode node, const char (&name)[Size]) {
  return ts_node_child_by_field_name(node, name, Size - 1);
}

inline std::vector<TSNode> children(TSNode node) {
  std::vector<TSNode> result;
  const auto count = ts_node_named_child_count(node);
  result.reserve(count);
  for (std::uint32_t index = 0; index < count; ++index) {
    const auto child = ts_node_named_child(node, index);
    if (!is(child, "comment")) result.push_back(child);
  }
  return result;
}

inline SourceRange range(TSNode node) {
  return {ts_node_start_byte(node), ts_node_end_byte(node)};
}

inline std::string_view text(std::string_view source, TSNode node) {
  if (ts_node_is_null(node)) return {};
  const auto loc = range(node);
  return source.substr(loc.start, loc.end - loc.start);
}

inline std::string reference(std::string_view source, TSNode node) {
  if (!is(node, "identifier") && !is(node, "field_expression") && !is(node, "qualified_identifier"))
    return {};
  std::string result(text(source, node));
  std::erase_if(result, [](char byte) { return byte == ' ' || byte == '\n' || byte == '\r' || byte == '\t'; });
  return result;
}

inline std::string callee(std::string_view source, TSNode node) {
  if (!is(node, "call_expression")) return {};
  auto name = reference(source, field(node, "function"));
  if (name.starts_with("::")) name.erase(0, 2);
  return name;
}

inline TSNode declarator_name(TSNode node) {
  while (!ts_node_is_null(node)) {
    if (is(node, "identifier") || is(node, "qualified_identifier")) return node;
    node = field(node, "declarator");
  }
  return node;
}

inline bool has_call(TSNode node, std::string_view source, std::string_view name) {
  if (callee(source, node) == name) return true;
  for (const auto child : children(node))
    if (has_call(child, source, name)) return true;
  return false;
}

}  // namespace plainroot::designer::cpp
