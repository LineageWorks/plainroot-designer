#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace plainroot::designer {

inline constexpr std::size_t maximum_nodes = 32;
inline constexpr std::size_t maximum_label_bytes = 160;
inline constexpr std::size_t maximum_value_bytes = 2048;
inline constexpr std::size_t maximum_action_bytes = 64;
inline constexpr std::size_t maximum_document_bytes = 256 * 1024;

using NodeId = std::int32_t;

enum class Kind { label, text_field, toggle, button, markdown };

struct Node {
  NodeId id = 0;
  Kind kind = Kind::label;
  std::string label;
  std::string value;
  std::string action;
  bool checked = false;

  bool operator==(const Node&) const = default;
};

struct Document {
  std::vector<Node> nodes;
  NodeId next_id = 1;

  bool operator==(const Document&) const = default;
};

std::string_view kind_name(Kind kind);
std::string binding_id(NodeId id);
std::string slot_id(NodeId id);
bool valid_label(std::string_view label);
bool valid_action_id(std::string_view action);
bool valid_document(const Document& document);
std::optional<Document> decode_document(std::string_view bytes);
std::optional<std::string> encode_document(const Document& document);

class History {
 public:
  const Document& document() const { return document_; }
  bool can_undo() const { return !undo_.empty(); }
  bool can_redo() const { return !redo_.empty(); }

  void reset(Document document);
  bool commit(Document document);
  bool undo();
  bool redo();

 private:
  bool restore(std::vector<Document>& from, std::vector<Document>& to);

  Document document_;
  std::vector<Document> undo_;
  std::vector<Document> redo_;
};

}  // namespace plainroot::designer
