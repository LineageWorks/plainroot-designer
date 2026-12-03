#include "design_files.hpp"
#include "source_export.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <sys/stat.h>

namespace {

struct TemporaryDirectory {
  std::filesystem::path path;
  ~TemporaryDirectory() {
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }
};

}  // namespace

int main(int argc, char** argv) {
  using namespace plainroot::designer;
  auto sample = std::string("/tmp/plainroot-designer-source-XXXXXX");
  if (!mkdtemp(sample.data())) return 1;
  const TemporaryDirectory temporary{sample};
  const auto target = (temporary.path / "view.hpp").string();

  constexpr std::string_view original = "same\nold\n";
  constexpr std::string_view generated = "same\nnew\n";
  const auto matches = [&](std::string_view expected) {
    const auto file = read_source_export(target);
    return file.state == SourceFileState::readable && file.bytes == expected;
  };
  if (argc == 2 && std::string_view(argv[1]) == "--concurrent-edit") {
    if (write_source_export(target, original).state != SourceWriteState::written ||
        write_source_export(target, generated, original).state != SourceWriteState::changed ||
        !matches("// edited during export\n")) {
      std::cerr << "A late edit must survive the exchange and restore the previous file\n";
      return 1;
    }
    return 0;
  }
  if (read_source_export(target).state != SourceFileState::missing ||
      write_source_export(target, original).state != SourceWriteState::written ||
      write_source_export(target, generated).state != SourceWriteState::changed || !matches(original) ||
      write_source_export(target, generated, "older bytes").state != SourceWriteState::changed || !matches(original) ||
      chmod(target.c_str(), 0640) != 0 ||
      write_source_export(target, generated, original).state != SourceWriteState::written || !matches(generated)) {
    std::cerr << "A new export must keep prior files and a reviewed replacement must match the snapshot\n";
    return 1;
  }
  struct stat info{};
  if (stat(target.c_str(), &info) != 0 || (info.st_mode & 0777) != 0640) return 1;
  const auto link = temporary.path / "linked.hpp";
  std::filesystem::create_symlink(target, link);
  if (read_source_export(link.string()).state != SourceFileState::unavailable ||
      write_source_export(link.string(), original, generated).state != SourceWriteState::changed ||
      !std::filesystem::is_symlink(link) || !matches(generated)) {
    std::cerr << "A symlink may neither provide nor receive a reviewed export\n";
    return 1;
  }

  const auto patch = compare_source("start\nold\nend", "start\nnew\nend\n", "missing newline");
  if (!patch.complete || !patch.text.starts_with("@@ -1,3 +1,3 @@\n") ||
      !patch.text.contains("-old\n") || !patch.text.contains("+new\n") ||
      !patch.text.contains("-end\n\\ missing newline\n") ||
      !compare_source(original, original, "").text.empty() ||
      !compare_source("line\r\n", "line\n", "").text.contains("-line\\r\n")) {
    std::cerr << "The comparison must show exact changed lines and changes to line endings\n";
    return 1;
  }
  const std::string middle = "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n";
  const auto separate = compare_source("old\n" + middle + "before\n",
      "new\n" + middle + "after\n", "");
  const auto incomplete = compare_source(std::string(50 * 1024, 'x'), generated, "");
  if (!separate.complete || !separate.text.contains("@@ -1,4 +1,4 @@") ||
      !separate.text.contains("@@ -9,4 +9,4 @@") || separate.text.contains(" 5\n") ||
      incomplete.complete || incomplete.text.size() > 48 * 1024) {
    std::cerr << "Separate edits need separate hunks and long output must report truncation\n";
    return 1;
  }
}
