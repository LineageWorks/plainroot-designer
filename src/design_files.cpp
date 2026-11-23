#include "design_files.hpp"

#include "design_document.hpp"

#include <plainroot/core/filesystem.hpp>

#include <filesystem>
#include <fcntl.h>

namespace plainroot::designer {

std::optional<std::string> read_design_file(std::string_view path) {
  plainroot::core::filesystem::Buffer buffer;
  if (plainroot::core::filesystem::read_utf8(path, buffer, {maximum_document_bytes}) !=
      PLAINROOT_CORE_FS_OK)
    return std::nullopt;
  return std::string(buffer.text());
}

plainroot_core_fs_result_v1 write_design_file(std::string_view path, std::string_view bytes) {
  return plainroot::core::filesystem::write_utf8(path, bytes, {
      PLAINROOT_CORE_FS_WRITE_PRESERVE_PERMISSIONS | PLAINROOT_CORE_FS_WRITE_DURABLE});
}

bool same_file(std::string_view left, std::string_view right) {
  if (left.empty() || right.empty()) return false;
  if (left == right) return true;
  std::error_code error;
  return std::filesystem::equivalent(left, right, error);
}

bool write_application_bundle(std::string_view path, const ApplicationBundle& files) {
  std::filesystem::path target(path);
  if (!target.has_filename()) target = target.parent_path();
  if (!target.has_filename() || target.filename() == "." || target.filename() == "..") return false;
  auto staging = (target.parent_path() / ".plainroot-designer-XXXXXX").string();
  if (!mkdtemp(staging.data())) return false;
  struct StagingDirectory {
    const std::string& path;
    ~StagingDirectory() {
      std::error_code error;
      std::filesystem::remove_all(path, error);
    }
  } cleanup{staging};
  for (const auto& [name, bytes] : files) {
    const std::filesystem::path filename(name);
    if (filename != filename.filename() || name == "." || name == ".." ||
        write_design_file((std::filesystem::path(staging) / filename).string(), bytes) !=
            PLAINROOT_CORE_FS_OK) return false;
  }
  return renameat2(AT_FDCWD, staging.c_str(), AT_FDCWD, target.c_str(), RENAME_NOREPLACE) == 0;
}

}  // namespace plainroot::designer
