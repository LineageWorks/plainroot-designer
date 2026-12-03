#pragma once

#include "design_document.hpp"

#include <span>

namespace plainroot::designer {

struct NodeSourceRange {
  NodeId node;
  std::size_t begin;
  std::size_t end;
  bool operator==(const NodeSourceRange&) const = default;
};

const NodeSourceRange* find_source_node(std::span<const NodeSourceRange> ranges,
                                       std::size_t anchor, std::size_t cursor);

struct ViewSources {
  std::string cpp;
  std::string lua;
  std::vector<NodeSourceRange> cpp_ranges;
  std::vector<NodeSourceRange> lua_ranges;
};

std::optional<ViewSources> generate_views(const Document& document);

}  // namespace plainroot::designer
