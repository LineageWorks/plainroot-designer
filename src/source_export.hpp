#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace plainroot::designer {

enum class SourceFileState { missing, readable, unavailable };
struct SourceFile {
  SourceFileState state;
  std::string bytes;
};

enum class SourceWriteState { written, not_durable, changed, failed, retained_previous };
struct SourceWriteResult {
  SourceWriteState state;
  std::string previous_file;
};

SourceFile read_source_export(std::string_view path);
SourceWriteResult write_source_export(std::string_view path, std::string_view source,
                                      std::optional<std::string_view> reviewed = {});

struct SourceDiff {
  std::string text;
  bool complete = true;
};

SourceDiff compare_source(std::string_view disk, std::string_view generated, std::string_view no_newline);

}  // namespace plainroot::designer
