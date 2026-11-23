#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace plainroot::designer {

struct SourceRange {
  std::size_t start = 0;
  std::size_t end = 0;
};

// The key is empty for an array entry. Ranges use zero-based UTF-8 byte
// offsets and exclude the end byte.
struct LuaLiteral {
  enum class Type { table, string, number, boolean, nil };
  Type type = Type::nil;
  std::string key;
  std::string text;
  std::vector<LuaLiteral> fields;
  SourceRange range;

  const LuaLiteral* field(std::string_view name) const;
};

std::optional<LuaLiteral> parse_lua_literals(std::string_view source);

}  // namespace plainroot::designer
