#include "design_files.hpp"

#include "design_document.hpp"

#include <plainroot/core/filesystem.hpp>

#include <filesystem>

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

}  // namespace plainroot::designer
