#pragma once

#include "application_design.hpp"

namespace plainroot::designer {

// Half-open UTF-8 byte offsets in the immutable import snapshot.
struct SourceRange {
  std::size_t start = 0;
  std::size_t end = 0;
};

enum class Recovery { complete, partial, opaque };
enum class ImportLanguage { lua, cpp };

enum class ImportIssueKind {
  unsupported_view_field, unmapped_text_metadata, invalid_properties,
  unsupported_widget, reduced_limit, slot_flex, unsupported_property,
  unresolved_cpp, dynamic_cpp, host_callback,
};

struct ImportIssue {
  ImportIssueKind kind;
  SourceRange range;
  std::string field;
};

struct ImportedNode {
  NodeId id;
  Recovery recovery;
  SourceRange range;
  std::string label;
  std::string fingerprint;
  std::vector<ImportIssue> issues;
};

struct ImportReport {
  std::string path;
  std::string fingerprint;
  std::vector<ImportedNode> nodes;
  std::vector<ImportIssue> issues;
};

struct ImportedView {
  Document design;
  ImportReport report;
};

enum class ImportBundleContents { design, design_and_code };

std::string source_fingerprint(std::string_view bytes);
std::optional<ApplicationBundle> import_bundle(const ImportedView& view,
    ImportBundleContents contents = ImportBundleContents::design);

}  // namespace plainroot::designer
