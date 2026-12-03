#include "source_export.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace plainroot::designer {
namespace {

constexpr std::size_t maximum_lines = 16384;
constexpr std::size_t maximum_matrix_cells = 1024 * 1024;
constexpr std::size_t maximum_diff_bytes = 48 * 1024;
constexpr std::size_t context_lines = 3;

std::optional<std::vector<std::string_view>> split_lines(std::string_view source) {
  std::vector<std::string_view> lines;
  while (!source.empty()) {
    if (lines.size() == maximum_lines) return std::nullopt;
    const auto end = source.find('\n');
    const auto size = end == std::string_view::npos ? source.size() : end + 1;
    lines.push_back(source.substr(0, size));
    source.remove_prefix(size);
  }
  return lines;
}

struct Line {
  char change;
  std::string_view text;
  std::size_t disk;
  std::size_t generated;
};

}  // namespace

SourceDiff compare_source(std::string_view disk, std::string_view generated, std::string_view no_newline) {
  if (disk == generated) return {};
  const auto before = split_lines(disk);
  const auto after = split_lines(generated);
  if (!before || !after) return {{}, false};
  const auto& old = *before;
  const auto& next = *after;
  std::size_t prefix = 0;
  while (prefix < old.size() && prefix < next.size() && old[prefix] == next[prefix]) ++prefix;
  std::size_t suffix = 0;
  while (suffix < old.size() - prefix && suffix < next.size() - prefix &&
         old[old.size() - suffix - 1] == next[next.size() - suffix - 1]) ++suffix;
  const auto old_end = old.size() - suffix;
  const auto new_end = next.size() - suffix;

  std::vector<Line> edits;
  std::size_t from = prefix > context_lines ? prefix - context_lines : 0;
  std::size_t to = from;
  const auto append = [&](char change, std::string_view text) {
    edits.push_back({change, text, from, to});
    from += change != '+';
    to += change != '-';
  };
  while (from < prefix) append(' ', old[from]);

  // Long, very different files can be reviewed as one replacement without
  // allocating a quadratic matrix. Small edits retain their separate hunks.
  const auto width = new_end - prefix + 1;
  const auto height = old_end - prefix + 1;
  if (width * height <= maximum_matrix_cells) {
    std::vector<std::uint32_t> common(width * height, 0);
    const auto cell = [&](std::size_t row, std::size_t column) -> auto& {
      return common[(row - prefix) * width + column - prefix];
    };
    for (auto row = old_end; row-- > prefix;) {
      for (auto column = new_end; column-- > prefix;) {
        cell(row, column) = old[row] == next[column]
            ? 1 + cell(row + 1, column + 1)
            : std::max(cell(row + 1, column), cell(row, column + 1));
      }
    }
    while (from < old_end && to < new_end) {
      if (old[from] == next[to]) append(' ', old[from]);
      else if (cell(from + 1, to) >= cell(from, to + 1)) append('-', old[from]);
      else append('+', next[to]);
    }
  }
  while (from < old_end) append('-', old[from]);
  while (to < new_end) append('+', next[to]);
  for (std::size_t index = 0; index < std::min(suffix, context_lines); ++index)
    append(' ', old[from]);

  SourceDiff result;
  const auto render = [&](std::size_t start, std::size_t end) {
    const auto& first = edits[start];
    const auto& last = edits[end - 1];
    const auto disk_count = last.disk + (last.change != '+') - first.disk;
    const auto generated_count = last.generated + (last.change != '-') - first.generated;
    std::string hunk = "@@ -" + std::to_string(first.disk + (disk_count != 0)) + "," +
        std::to_string(disk_count) + " +" + std::to_string(first.generated + (generated_count != 0)) +
        "," + std::to_string(generated_count) + " @@\n";
    for (auto line = start; line < end; ++line) {
      const auto& [change, text, disk_line, generated_line] = edits[line];
      if (hunk.size() + text.size() + result.text.size() + 1 > maximum_diff_bytes) return false;
      hunk += change;
      if (text.ends_with("\r\n")) {
        hunk += text.substr(0, text.size() - 2);
        hunk += "\\r\n";
      } else {
        hunk += text;
        if (!text.ends_with('\n')) {
          hunk += "\n\\ ";
          hunk += no_newline;
          hunk += '\n';
        }
      }
    }
    if (hunk.size() + result.text.size() > maximum_diff_bytes) return false;
    result.text += hunk;
    return true;
  };
  for (std::size_t start = 0; start < edits.size();) {
    auto last_change = start + std::min(context_lines, edits.size() - start);
    for (auto index = start; index < edits.size() && index <= last_change + 2 * context_lines; ++index)
      if (edits[index].change != ' ') last_change = index;
    const auto end = std::min(edits.size(), last_change + context_lines + 1);
    if (!render(start, end)) return {std::move(result.text), false};
    const auto next_change = std::find_if(edits.begin() + end, edits.end(),
        [](const Line& line) { return line.change != ' '; });
    if (next_change == edits.end()) break;
    start = static_cast<std::size_t>(next_change - edits.begin()) - context_lines;
  }
  return result;
}

}  // namespace plainroot::designer
