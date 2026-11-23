#include "lua_literals.hpp"

#include "design_document.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <set>

namespace plainroot::designer {
namespace {

constexpr std::size_t maximum_depth = 24;
constexpr std::size_t maximum_literals = 4096;

constexpr bool identifier_start(char byte) {
  return (byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z') || byte == '_';
}

constexpr bool digit(char byte) { return byte >= '0' && byte <= '9'; }
constexpr bool identifier_byte(char byte) { return identifier_start(byte) || digit(byte); }

constexpr bool whitespace(char byte) {
  return byte == ' ' || byte == '\t' || byte == '\r' || byte == '\n' ||
      byte == '\v' || byte == '\f';
}

bool keyword(std::string_view name) {
  constexpr std::array<std::string_view, 22> words{
      "and", "break", "do", "else", "elseif", "end", "false", "for", "function",
      "goto", "if", "in", "local", "nil", "not", "or", "repeat", "return",
      "then", "true", "until", "while"};
  return std::ranges::find(words, name) != words.end();
}

class Reader {
 public:
  explicit Reader(std::string_view source) : source_(source) {}

  std::optional<LuaLiteral> parse() {
    if (source_.size() > maximum_document_bytes || !skip_trivia() || identifier() != "return" ||
        !skip_trivia() || peek() != '{') return std::nullopt;
    LuaLiteral result;
    if (!value(result, 0) || !skip_trivia()) return std::nullopt;
    if (take(';') && !skip_trivia()) return std::nullopt;
    if (offset_ != source_.size()) return std::nullopt;
    return result;
  }

 private:
  char peek() const { return offset_ < source_.size() ? source_[offset_] : '\0'; }

  bool take(char expected) {
    if (peek() != expected) return false;
    ++offset_;
    return true;
  }

  bool skip_trivia() {
    while (true) {
      while (whitespace(peek())) ++offset_;
      if (!source_.substr(offset_).starts_with("--")) return true;
      offset_ += 2;
      // A bracket with a matching opening delimiter is a long comment.
      const auto start = offset_;
      if (take('[')) {
        while (take('=')) {}
        if (take('[')) {
          const auto delimiter = "]" + std::string(offset_ - start - 2, '=') + "]";
          const auto end = source_.find(delimiter, offset_);
          if (end == source_.npos) return false;
          offset_ = end + delimiter.size();
          continue;
        }
      }
      const auto line_end = source_.find_first_of("\r\n", start);
      offset_ = line_end == source_.npos ? source_.size() : line_end;
    }
  }

  std::string_view identifier() {
    if (!identifier_start(peek())) return {};
    const auto start = offset_++;
    while (identifier_byte(peek())) ++offset_;
    return source_.substr(start, offset_ - start);
  }

  bool string(std::string& text) {
    const auto quote = source_[offset_++];
    while (offset_ < source_.size()) {
      const auto byte = source_[offset_++];
      if (byte == quote) return true;
      if (byte == '\r' || byte == '\n' || byte == '\0') return false;
      if (byte != '\\') {
        text += byte;
        continue;
      }
      if (offset_ == source_.size()) return false;
      switch (const auto escape = source_[offset_++]) {
        case 'n': text += '\n'; break;
        case 'r': text += '\r'; break;
        case 't': text += '\t'; break;
        case '\\': case '"': case '\'': text += escape; break;
        default: return false;
      }
    }
    return false;
  }

  bool number(std::string& text) {
    const auto start = offset_;
    (void)take('-');
    while (digit(peek())) ++offset_;
    if (take('.')) while (digit(peek())) ++offset_;
    if (take('e') || take('E')) {
      if (!take('+')) (void)take('-');
      while (digit(peek())) ++offset_;
    }
    const auto token = source_.substr(start, offset_ - start);
    double result = 0;
    const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), result);
    if (error != std::errc{} || end != token.data() + token.size() || !std::isfinite(result))
      return false;
    text = token;
    return true;
  }

  bool table(LuaLiteral& result, std::size_t depth) {
    std::set<std::string, std::less<>> keys;
    if (!skip_trivia()) return false;
    while (!take('}')) {
      LuaLiteral entry;
      const auto start = offset_;
      const auto key = identifier();
      if (!skip_trivia()) return false;
      if (!key.empty() && take('=')) {
        if (keyword(key) || !keys.emplace(key).second || !skip_trivia()) return false;
        entry.key = key;
      } else {
        offset_ = start;
      }
      if (!value(entry, depth + 1) || !skip_trivia()) return false;
      entry.range.start = start;
      result.fields.push_back(std::move(entry));
      if (take('}')) return true;
      if ((!take(',') && !take(';')) || !skip_trivia()) return false;
    }
    return true;
  }

  bool value(LuaLiteral& result, std::size_t depth) {
    if (depth > maximum_depth || ++count_ > maximum_literals) return false;
    result.range.start = offset_;
    if (take('{')) {
      result.type = LuaLiteral::Type::table;
      if (!table(result, depth)) return false;
    } else if (peek() == '\'' || peek() == '"') {
      result.type = LuaLiteral::Type::string;
      if (!string(result.text)) return false;
    } else if (digit(peek()) || peek() == '-' || peek() == '.') {
      result.type = LuaLiteral::Type::number;
      if (!number(result.text)) return false;
    } else {
      const auto name = identifier();
      if (name == "true" || name == "false") {
        result.type = LuaLiteral::Type::boolean;
        result.text = name;
      } else if (name != "nil") {
        return false;
      }
    }
    result.range.end = offset_;
    return true;
  }

  std::string_view source_;
  std::size_t offset_ = 0;
  std::size_t count_ = 0;
};

}  // namespace

const LuaLiteral* LuaLiteral::field(std::string_view name) const {
  const auto found = std::ranges::find(fields, name, &LuaLiteral::key);
  return found == fields.end() ? nullptr : &*found;
}

std::optional<LuaLiteral> parse_lua_literals(std::string_view source) {
  return Reader(source).parse();
}

}  // namespace plainroot::designer
