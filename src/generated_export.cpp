#include "application_export.hpp"

#include "design_files.hpp"
#include "source_export.hpp"

#include <glib.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <memory>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

#include <plainroot/core/filesystem.hpp>

namespace plainroot::designer {
namespace {

constexpr char history_name[] = ".plainroot-designer-export";
constexpr std::string_view history_header = "PLAINROOT-DESIGNER-EXPORT 1\n";
constexpr std::string_view messages_name = "messages.pot";
constexpr std::size_t maximum_members = 64;
constexpr std::size_t maximum_member_bytes = 16 * 1024 * 1024;
using Checksums = std::map<std::string, std::string, std::less<>>;

struct Descriptor {
  explicit Descriptor(int descriptor) : fd(descriptor) {}
  Descriptor(const Descriptor&) = delete;
  Descriptor& operator=(const Descriptor&) = delete;
  ~Descriptor() { if (fd >= 0) (void)close(fd); }
  const int fd;
};

constexpr int directory_flags = O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW;

constexpr int file_flags = O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK;

std::optional<std::string> read_regular_file(int file, std::size_t limit) {
  struct stat info{};
  if (file < 0 || fstat(file, &info) != 0 || !S_ISREG(info.st_mode) || info.st_size < 0 ||
      static_cast<std::uint64_t>(info.st_size) > limit) return std::nullopt;
  std::string bytes;
  bytes.reserve(static_cast<std::size_t>(info.st_size));
  std::array<char, 16384> buffer{};
  for (;;) {
    const auto count = pread(file, buffer.data(), buffer.size(), static_cast<off_t>(bytes.size()));
    if (count < 0 && errno == EINTR) continue;
    if (count < 0 || static_cast<std::size_t>(count) > limit - bytes.size()) return std::nullopt;
    if (count == 0) return bytes;
    bytes.append(buffer.data(), count);
  }
}

std::optional<std::string> read_member(int directory, const char* name, std::size_t limit) {
  const Descriptor file(openat(directory, name, file_flags));
  return read_regular_file(file.fd, limit);
}

std::string digest(std::string_view bytes) {
  const std::unique_ptr<gchar, decltype(&g_free)> checksum(
      g_compute_checksum_for_data(G_CHECKSUM_SHA256, reinterpret_cast<const guchar*>(bytes.data()), bytes.size()),
      g_free);
  return checksum.get();
}

bool valid_member(std::string_view name) {
  return !name.empty() && name.size() <= 128 && name != "." && name != ".." && name != history_name &&
      name.find_first_not_of("-.0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ_abcdefghijklmnopqrstuvwxyz") ==
          std::string_view::npos;
}

std::optional<Checksums> checksums(const ApplicationBundle& bundle) {
  if (bundle.empty() || bundle.size() > maximum_members) return std::nullopt;
  Checksums result;
  for (const auto& [name, bytes] : bundle) {
    if (!valid_member(name) || bytes.size() > maximum_member_bytes) return std::nullopt;
    result.emplace(name, digest(bytes));
  }
  return result;
}

std::string encode_history(const Checksums& files) {
  std::string history(history_header);
  for (const auto& [name, checksum] : files) history += checksum + "  " + name + '\n';
  return history;
}

std::optional<Checksums> decode_history(std::string_view bytes) {
  if (!bytes.starts_with(history_header)) return std::nullopt;
  bytes.remove_prefix(history_header.size());
  Checksums expected;
  while (!bytes.empty()) {
    constexpr std::size_t sha_length = 64;
    const auto newline = bytes.find('\n');
    if (newline <= sha_length + 2 || newline == std::string_view::npos ||
        bytes.substr(sha_length, 2) != "  " || expected.size() == maximum_members) return std::nullopt;
    const auto checksum = bytes.substr(0, sha_length);
    const auto name = bytes.substr(sha_length + 2, newline - sha_length - 2);
    if (!valid_member(name) || checksum.find_first_not_of("0123456789abcdef") != std::string_view::npos ||
        !expected.emplace(name, checksum).second) return std::nullopt;
    bytes.remove_prefix(newline + 1);
  }
  if (expected.empty()) return std::nullopt;
  return expected;
}

ApplicationExportResult compare_files(int directory, const Checksums& expected, bool ignore_messages = false) {
  ApplicationExportResult result{ExportState::current, {}, {}};
  const auto close_directory = [](DIR* stream) { (void)closedir(stream); };
  const int descriptor = openat(directory, ".", directory_flags);
  const std::unique_ptr<DIR, decltype(close_directory)> entries(
      descriptor < 0 ? nullptr : fdopendir(descriptor), close_directory);
  if (!entries) {
    if (descriptor >= 0) (void)close(descriptor);
    return {ExportState::unavailable, {}, {}};
  }
  std::size_t count = 0;
  for (;;) {
    errno = 0;
    const auto* entry = readdir(entries.get());
    if (!entry) {
      if (errno) return {ExportState::unavailable, {}, {}};
      break;
    }
    const std::string_view name(entry->d_name);
    if (name == "." || name == ".." || name == history_name || (ignore_messages && name == messages_name)) continue;
    if (++count > 2 * maximum_members) return {ExportState::unavailable, {}, {}};
    if (!expected.contains(name)) result.files.emplace(name, ExportDifference::extra);
  }
  for (const auto& [name, checksum] : expected) {
    if (ignore_messages && name == messages_name) continue;
    struct stat info{};
    if (fstatat(directory, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0 && errno == ENOENT) {
      result.files.emplace(name, ExportDifference::missing);
      continue;
    }
    const auto bytes = read_member(directory, name.c_str(), maximum_member_bytes);
    if (!bytes || digest(*bytes) != checksum) result.files.emplace(name, ExportDifference::changed);
  }
  if (!result.files.empty()) result.state = ExportState::differences;
  return result;
}

std::filesystem::path export_path(std::string_view path) {
  if (path.empty() || path.find('\0') != std::string_view::npos) return {};
  std::filesystem::path target(path);
  if (!target.has_filename()) target = target.parent_path();
  if (!target.has_filename() || target.filename() == "." || target.filename() == "..") return {};
  return target;
}

bool name_refers_to(int parent, const char* name, int descriptor) {
  struct stat actual{}, expected{};
  return fstatat(parent, name, &actual, AT_SYMLINK_NOFOLLOW) == 0 && fstat(descriptor, &expected) == 0 &&
      actual.st_dev == expected.st_dev && actual.st_ino == expected.st_ino;
}

struct Staging {
  explicit Staging(int parent) {
    // Keep publication and cleanup anchored to the open parent directory.
    auto scratch = "/proc/self/fd/" + std::to_string(parent) + "/.plainroot-designer-XXXXXX";
    if (mkdtemp(scratch.data())) path = scratch;
  }
  std::filesystem::path path;
  bool keep = false;
  ~Staging() {
    if (path.empty() || keep) return;
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }
};

}  // namespace

ApplicationExportResult check_application_export(std::string_view directory, const ApplicationBundle& bundle,
                                                bool ignore_messages) {
  const auto target = export_path(directory);
  const auto expected = checksums(bundle);
  if (target.empty() || !expected) return {ExportState::unavailable, {}, {}};
  const Descriptor existing(open(target.c_str(), directory_flags));
  if (existing.fd < 0) return {ExportState::unavailable, {}, {}};
  return compare_files(existing.fd, *expected, ignore_messages);
}

ApplicationExportResult regenerate_application_export(std::string_view directory, const ApplicationBundle& bundle) {
  const auto target = export_path(directory);
  const auto expected = checksums(bundle);
  if (target.empty() || !expected) return {ExportState::failed, {}, {}};
  const auto parent_path = target.has_parent_path() ? target.parent_path() : std::filesystem::path(".");
  const auto name = target.filename().string();
  const Descriptor parent(open(parent_path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
  if (parent.fd < 0 || flock(parent.fd, LOCK_EX | LOCK_NB) != 0) return {ExportState::unavailable, {}, {}};
  const Descriptor existing(openat(parent.fd, name.c_str(), directory_flags));
  if (existing.fd < 0 && errno != ENOENT) return {ExportState::unavailable, {}, {}};

  std::optional<std::string> previous_history;
  Checksums previous_files = *expected;
  if (existing.fd >= 0) {
    struct stat info{};
    if (fstatat(existing.fd, history_name, &info, AT_SYMLINK_NOFOLLOW) == 0) {
      previous_history = read_member(existing.fd, history_name, 16384);
      const auto history = previous_history ? decode_history(*previous_history) : std::nullopt;
      if (!history) return {ExportState::invalid_history, {}, {}};
      previous_files = *history;
    } else if (errno != ENOENT) {
      return {ExportState::invalid_history, {}, {}};
    }
    auto comparison = compare_files(existing.fd, previous_files);
    if (comparison.state != ExportState::current) {
      if (!previous_history && comparison.state == ExportState::differences)
        comparison.state = ExportState::untracked;
      return comparison;
    }
    if (previous_history && previous_files == *expected) return comparison;
  }

  Staging staging(parent.fd);
  if (staging.path.empty()) return {ExportState::failed, {}, {}};
  const Descriptor scratch_fd(open(staging.path.c_str(), directory_flags));
  if (scratch_fd.fd < 0) return {ExportState::failed, {}, {}};
  auto output = bundle;
  output.emplace(history_name, encode_history(*expected));
  if (!write_application_bundle((staging.path / "bundle").string(), output)) return {ExportState::failed, {}, {}};
  const Descriptor replacement(openat(scratch_fd.fd, "bundle", directory_flags));
  if (replacement.fd < 0) return {ExportState::failed, {}, {}};

  const auto verify_previous = [&] {
    struct stat info{};
    const bool has_history = fstatat(existing.fd, history_name, &info, AT_SYMLINK_NOFOLLOW) == 0;
    if (has_history != previous_history.has_value() || (!has_history && errno != ENOENT) ||
        (has_history && read_member(existing.fd, history_name, 16384) != previous_history))
      return ApplicationExportResult{ExportState::invalid_history, {}, {}};
    return compare_files(existing.fd, previous_files);
  };
  if (existing.fd >= 0) {
    if (!name_refers_to(parent.fd, name.c_str(), existing.fd)) return {ExportState::unavailable, {}, {}};
    auto comparison = verify_previous();
    if (comparison.state != ExportState::current) return comparison;
  }

  const unsigned mode = existing.fd < 0 ? RENAME_NOREPLACE : RENAME_EXCHANGE;
  if (renameat2(scratch_fd.fd, "bundle", parent.fd, name.c_str(), mode) != 0)
    return {ExportState::failed, {}, {}};

  if (existing.fd >= 0) {
    // Check the displaced directory too. An uncoordinated writer can change
    // the destination between the final read and the exchange.
    auto comparison = name_refers_to(scratch_fd.fd, "bundle", existing.fd)
        ? verify_previous() : ApplicationExportResult{ExportState::unavailable, {}, {}};
    if (comparison.state != ExportState::current) {
      if (name_refers_to(parent.fd, name.c_str(), replacement.fd) &&
          renameat2(scratch_fd.fd, "bundle", parent.fd, name.c_str(), RENAME_EXCHANGE) == 0) {
        (void)fsync(parent.fd);
        return comparison;
      }
      staging.keep = true;
      comparison.state = ExportState::retained_previous;
      comparison.previous_directory = (parent_path / staging.path.filename() / "bundle").string();
      return comparison;
    }
  }
  if (fsync(scratch_fd.fd) != 0 || fsync(parent.fd) != 0) return {ExportState::not_durable, {}, {}};
  return {ExportState::written, {}, {}};
}

SourceFile read_source_export(std::string_view path) {
  if (path.empty() || path.find('\0') != std::string_view::npos)
    return {SourceFileState::unavailable, {}};
  const std::string name(path);
  const Descriptor file(open(name.c_str(), file_flags));
  if (file.fd < 0)
    return {errno == ENOENT ? SourceFileState::missing : SourceFileState::unavailable, {}};
  auto contents = read_regular_file(file.fd, maximum_member_bytes);
  if (!contents || contents->find('\0') != std::string::npos ||
      !g_utf8_validate(contents->data(), contents->size(), nullptr))
    return {SourceFileState::unavailable, {}};
  return {SourceFileState::readable, std::move(*contents)};
}

SourceWriteResult write_source_export(std::string_view path, std::string_view source,
                                      std::optional<std::string_view> reviewed) {
  if (!reviewed) {
    const auto result = plainroot::core::filesystem::write_utf8(path, source, {
        PLAINROOT_CORE_FS_WRITE_NO_REPLACE | PLAINROOT_CORE_FS_WRITE_DURABLE});
    if (result == PLAINROOT_CORE_FS_OK) return {SourceWriteState::written, {}};
    if (result == PLAINROOT_CORE_FS_COMMITTED_NOT_DURABLE) return {SourceWriteState::not_durable, {}};
    if (result == PLAINROOT_CORE_FS_ALREADY_EXISTS) return {SourceWriteState::changed, {}};
    return {SourceWriteState::failed, {}};
  }

  const auto target = export_path(path);
  if (target.empty()) return {SourceWriteState::failed, {}};
  const auto parent_path = target.has_parent_path() ? target.parent_path() : std::filesystem::path(".");
  const auto name = target.filename().string();
  const Descriptor parent(open(parent_path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
  if (parent.fd < 0 || flock(parent.fd, LOCK_EX | LOCK_NB) != 0) return {SourceWriteState::failed, {}};
  const Descriptor existing(openat(parent.fd, name.c_str(), file_flags));
  struct stat mode{};
  if (existing.fd < 0 || fstat(existing.fd, &mode) != 0 || !S_ISREG(mode.st_mode))
    return {SourceWriteState::changed, {}};
  const auto unchanged = [&] {
    const auto bytes = read_regular_file(existing.fd, maximum_member_bytes);
    return bytes && *bytes == *reviewed;
  };
  if (!unchanged()) return {SourceWriteState::changed, {}};

  Staging staging(parent.fd);
  if (staging.path.empty() || write_design_file((staging.path / "source").string(), source) != PLAINROOT_CORE_FS_OK)
    return {SourceWriteState::failed, {}};
  const Descriptor scratch(open(staging.path.c_str(), directory_flags));
  const Descriptor replacement(openat(scratch.fd, "source", file_flags));
  if (scratch.fd < 0 || replacement.fd < 0 ||
      fchmod(replacement.fd, mode.st_mode & 0777) != 0 || fsync(replacement.fd) != 0)
    return {SourceWriteState::failed, {}};
  if (!name_refers_to(parent.fd, name.c_str(), existing.fd) || !unchanged()) return {SourceWriteState::changed, {}};
  if (renameat2(scratch.fd, "source", parent.fd, name.c_str(), RENAME_EXCHANGE) != 0)
    return {SourceWriteState::failed, {}};
  if (!name_refers_to(scratch.fd, "source", existing.fd) || !unchanged()) {
    if (name_refers_to(parent.fd, name.c_str(), replacement.fd) &&
        renameat2(scratch.fd, "source", parent.fd, name.c_str(), RENAME_EXCHANGE) == 0) {
      (void)fsync(parent.fd);
      return {SourceWriteState::changed, {}};
    }
    staging.keep = true;
    return {SourceWriteState::retained_previous, (parent_path / staging.path.filename() / "source").string()};
  }
  if (fsync(scratch.fd) != 0 || fsync(parent.fd) != 0) return {SourceWriteState::not_durable, {}};
  return {SourceWriteState::written, {}};
}

}  // namespace plainroot::designer
