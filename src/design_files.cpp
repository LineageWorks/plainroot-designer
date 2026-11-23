#include "design_files.hpp"

#include "design_document.hpp"

#include <plainroot/core/filesystem.hpp>
#include <unicode/ustring.h>

#include <cstdio>
#include <filesystem>
#include <fcntl.h>
#include <linux/openat2.h>
#include <memory>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace plainroot::designer {

std::optional<std::string> read_design_file(std::string_view path) {
  plainroot::core::filesystem::Buffer buffer;
  if (plainroot::core::filesystem::read_utf8(path, buffer, {maximum_document_bytes}) !=
      PLAINROOT_CORE_FS_OK)
    return std::nullopt;
  return std::string(buffer.text());
}

std::optional<std::string> read_project_view(const char* project, const char* relative_view) {
  const int directory = open(project, O_PATH | O_DIRECTORY | O_CLOEXEC);
  if (directory < 0) return std::nullopt;
  const open_how policy{
      .flags = O_RDONLY | O_NONBLOCK | O_CLOEXEC,
      .mode = 0,
      .resolve = RESOLVE_BENEATH | RESOLVE_NO_SYMLINKS};
  const int descriptor = static_cast<int>(syscall(SYS_openat2, directory, relative_view, &policy, sizeof(policy)));
  (void)close(directory);
  if (descriptor < 0) return std::nullopt;
  struct stat status{};
  if (fstat(descriptor, &status) != 0 || !S_ISREG(status.st_mode) ||
      status.st_size > static_cast<off_t>(maximum_document_bytes)) {
    (void)close(descriptor);
    return std::nullopt;
  }
  const auto close_stream = [](FILE* file) { (void)fclose(file); };
  const std::unique_ptr<FILE, decltype(close_stream)> stream(fdopen(descriptor, "rb"), close_stream);
  if (!stream) {
    (void)close(descriptor);
    return std::nullopt;
  }
  std::string bytes(maximum_document_bytes + 1, '\0');
  const auto length = fread(bytes.data(), 1, bytes.size(), stream.get());
  if (ferror(stream.get()) || length > maximum_document_bytes) return std::nullopt;
  bytes.resize(length);
  UErrorCode utf8_status = U_ZERO_ERROR;
  u_strFromUTF8(nullptr, 0, nullptr, bytes.data(), static_cast<int32_t>(length), &utf8_status);
  if (U_FAILURE(utf8_status) && utf8_status != U_BUFFER_OVERFLOW_ERROR) return std::nullopt;
  return bytes;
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
