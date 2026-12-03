#include "source_import.hpp"
#include "view_export.hpp"

#include <nlohmann/json.hpp>

#include <charconv>

namespace plainroot::designer {
namespace {

using Json = nlohmann::ordered_json;

std::string_view issue_code(ImportIssueKind issue) {
  switch (issue) {
    case ImportIssueKind::unsupported_view_field: return "unsupported_view_field";
    case ImportIssueKind::unmapped_text_metadata: return "unmapped_text_metadata";
    case ImportIssueKind::invalid_properties: return "invalid_or_unrepresentable_properties";
    case ImportIssueKind::unsupported_widget: return "unsupported_widget";
    case ImportIssueKind::reduced_limit: return "default_limit_reduced";
    case ImportIssueKind::slot_flex: return "slot_flex_adjusted";
    case ImportIssueKind::unsupported_property: return "unsupported_widget_field";
    case ImportIssueKind::unresolved_cpp: return "unresolved_cpp_reference";
    case ImportIssueKind::dynamic_cpp: return "dynamic_cpp_construction";
    case ImportIssueKind::host_callback: return "host_callback_requires_review";
  }
  return {};
}

Json location(SourceRange range) {
  return {{"start_byte", range.start}, {"end_byte", range.end}};
}

Json issues(const std::vector<ImportIssue>& entries) {
  auto result = Json::array();
  for (const auto& entry : entries) {
    auto item = location(entry.range);
    item["code"] = issue_code(entry.kind);
    if (!entry.field.empty()) item["field"] = entry.field;
    result.push_back(std::move(item));
  }
  return result;
}

}  // namespace

std::string source_fingerprint(std::string_view bytes) {
  std::uint64_t hash = 14695981039346656037ULL;
  for (const auto byte : bytes) {
    hash ^= static_cast<unsigned char>(byte);
    hash *= 1099511628211ULL;
  }
  std::array<char, 16> hex{};
  const auto result = std::to_chars(hex.data(), hex.data() + hex.size(), hash, 16);
  const std::string_view digits(hex.data(), result.ptr);
  return std::string(hex.size() - digits.size(), '0') + std::string(digits);
}

std::optional<ApplicationBundle> import_bundle(const ImportedView& view, ImportBundleContents contents) {
  const auto design = encode_document(view.design);
  if (!design) return std::nullopt;
  auto nodes = Json::array();
  for (const auto& node : view.report.nodes) {
    auto entry = location(node.range);
    entry["node_id"] = node.id;
    entry["status"] = node.recovery == Recovery::complete ? "complete" :
        node.recovery == Recovery::partial ? "partial" : "opaque";
    entry["fingerprint"] = node.fingerprint;
    entry["issues"] = issues(node.issues);
    nodes.push_back(std::move(entry));
  }
  try {
    const Json report{{"version", 1}, {"source", view.report.path},
        {"source_fingerprint", view.report.fingerprint}, {"fingerprint_algorithm", "fnv1a-64"},
        {"nodes", std::move(nodes)}, {"issues", issues(view.report.issues)}};
    ApplicationBundle bundle{{"view.json", *design}, {"import-report.json", report.dump(2) + '\n'}};
    if (contents == ImportBundleContents::design_and_code) {
      auto code = generate_views(view.design);
      if (!code) return std::nullopt;
      bundle.emplace("view.hpp", std::move(code->cpp));
      bundle.emplace("view.ui.lua", std::move(code->lua));
    }
    return bundle;
  } catch (const Json::exception&) {
    return std::nullopt;
  }
}

}  // namespace plainroot::designer
