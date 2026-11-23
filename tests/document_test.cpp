#include "design_document.hpp"
#include "view_export.hpp"

#include <iostream>

using namespace plainroot::designer;

int main() {
  Document design{{
      {1, Kind::label, "Appearance", {}, {}, false},
      {2, Kind::text_field, "Display name", "Plainroot \\", {}, false},
      {3, Kind::toggle, "Dark theme", {}, {}, true},
      {4, Kind::button, "Apply \"theme\"", {}, "form.apply", false},
      {5, Kind::markdown, "Help", "## Description\n\tSample", {}, false},
  }, 6};
  const auto check = [](bool result, std::string_view message) {
    if (!result) std::cerr << message << '\n';
    return result;
  };
  const auto encoded = encode_document(design);
  if (!check(encoded && decode_document(*encoded) == design,
             "Expected the native design to reopen with its stable IDs and values"))
    return 1;
  const auto a = generate_views(design);
  const auto b = generate_views(*decode_document(*encoded));
  if (!check(a && b && a->cpp == b->cpp && a->lua == b->lua &&
                 a->cpp.contains("markdown_5") && a->lua.contains("markdown_5") &&
                 a->cpp.contains("Apply \\\"theme\\\"") && a->lua.contains("Apply \\\"theme\\\""),
             "Expected deterministic, escaped output and a matching Markdown slot"))
    return 1;
  if (!check(!decode_document("{\"version\":2,\"next_id\":1,\"nodes\":[]}") &&
                 !decode_document("{\"version\":1,\"next_id\":2147483648,\"nodes\":[]}") &&
                 !decode_document(std::string(maximum_document_bytes + 1, ' ')),
             "Expected unsupported revisions, IDs, and oversized input to be rejected"))
    return 1;
  auto invalid = design;
  invalid.nodes[1].id = invalid.nodes[0].id;
  if (!check(!encode_document(invalid) && !generate_views(invalid),
             "Expected duplicate node IDs to be rejected"))
    return 1;
  History history;
  if (!check(history.commit(design) && history.undo() &&
                 history.document().nodes.empty() && history.document().next_id == 6 &&
                 history.redo() && history.document() == design && !history.redo(),
             "Expected undo and redo to retain the next stable identifier"))
    return 1;
}
