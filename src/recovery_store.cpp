#include "recovery_store.hpp"

#include <plainroot/core/filesystem.hpp>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdlib>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <tuple>
#include <unistd.h>
#include <utility>

namespace plainroot::designer {
namespace {

namespace fs = plainroot::core::filesystem;
constexpr std::string_view header = "PLAINROOT-DESIGNER-RECOVERY 1\n";
constexpr std::size_t maximum_path = 4096;
constexpr std::size_t maximum_draft = 2 * maximum_document_bytes + maximum_path + 256;

bool valid_id(std::string_view id) {
  return id.size() == 12 && id.starts_with("draft-") &&
      id.substr(6).find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") ==
          std::string_view::npos;
}

bool private_directory(const std::filesystem::path& path) {
  struct stat info{};
  return !path.empty() && lstat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode) &&
      info.st_uid == geteuid() && (info.st_mode & 0077) == 0;
}

bool valid_draft(const RecoveryDraft& draft) {
  return draft.path.size() <= maximum_path && draft.path.find('\0') == std::string::npos &&
      (draft.path.empty() || std::filesystem::path(draft.path).is_absolute()) &&
      draft.path.empty() == draft.baseline.empty() && draft.baseline.size() <= maximum_document_bytes &&
      !draft.contents.empty() && draft.contents.size() <= maximum_document_bytes &&
      draft.view.size() <= maximum_project_id_bytes && draft.selection >= 0;
}

std::optional<RecoveryDraft> decode(std::string_view bytes) {
  if (!bytes.starts_with(header)) return std::nullopt;
  bytes.remove_prefix(header.size());
  const auto number = [&bytes](auto& value) {
    const auto end = bytes.find('\n');
    if (end == std::string_view::npos || end > 16) return false;
    const auto result = std::from_chars(bytes.data(), bytes.data() + end, value);
    if (result.ec != std::errc{} || result.ptr != bytes.data() + end) return false;
    bytes.remove_prefix(end + 1);
    return true;
  };
  RecoveryDraft draft;
  if (!number(draft.selection)) return std::nullopt;
  for (auto* field : {&draft.path, &draft.baseline, &draft.contents, &draft.view}) {
    std::size_t size = 0;
    if (!number(size) || size > bytes.size()) return std::nullopt;
    field->assign(bytes.substr(0, size));
    bytes.remove_prefix(size);
  }
  if (!bytes.empty() || !valid_draft(draft)) return std::nullopt;
  return draft;
}

}  // namespace

std::filesystem::path RecoveryStore::default_directory() {
  if (const char* state = std::getenv("XDG_STATE_HOME"); state && *state == '/')
    return std::filesystem::path(state) / "plainroot/designer/recovery";
  if (const char* home = std::getenv("HOME"); home && *home == '/')
    return std::filesystem::path(home) / ".local/state/plainroot/designer/recovery";
  return {};
}

RecoveryLease::RecoveryLease(std::string path, int lock) : lock_path_(std::move(path)), lock_(lock) {}
RecoveryLease::RecoveryLease(RecoveryLease&& other) noexcept
    : lock_path_(std::move(other.lock_path_)), lock_(std::exchange(other.lock_, -1)) {}
RecoveryLease::~RecoveryLease() { if (lock_ >= 0) (void)close(lock_); }

std::optional<RecoveryDraft> RecoveryLease::read() const {
  fs::Buffer buffer;
  if (fs::read_bytes(lock_path_ + ".draft", buffer, {maximum_draft}) != PLAINROOT_CORE_FS_OK)
    return std::nullopt;
  return decode(buffer.text());
}

bool RecoveryLease::write(const RecoveryDraft& draft) const {
  if (!valid_draft(draft)) return false;
  std::string bytes(header);
  bytes += std::to_string(draft.selection) + '\n';
  for (const auto* field : {&draft.path, &draft.baseline, &draft.contents, &draft.view})
    bytes += std::to_string(field->size()) + '\n' + *field;
  return fs::write_bytes(lock_path_ + ".draft", std::as_bytes(std::span(bytes)),
      {PLAINROOT_CORE_FS_WRITE_DURABLE}) == PLAINROOT_CORE_FS_OK;
}

bool RecoveryLease::erase() const {
  if (unlink((lock_path_ + ".draft").c_str()) != 0 && errno != ENOENT) return false;
  (void)unlink(lock_path_.c_str());
  return true;
}

std::optional<RecoveryLease> RecoveryStore::create() const {
  if (directory_.empty()) return std::nullopt;
  std::error_code error;
  std::filesystem::create_directories(directory_.parent_path(), error);
  if (error || (mkdir(directory_.c_str(), 0700) != 0 && errno != EEXIST) || !private_directory(directory_))
    return std::nullopt;
  auto lock_path = (directory_ / "draft-XXXXXX").native();
  const int lock = mkostemp(lock_path.data(), O_CLOEXEC);
  if (lock < 0) return std::nullopt;
  RecoveryLease lease(std::move(lock_path), lock);
  if (flock(lock, LOCK_EX | LOCK_NB) == 0) return lease;
  (void)lease.erase();
  return std::nullopt;
}

std::optional<RecoveryLease> RecoveryStore::claim(std::string_view id) const {
  if (!valid_id(id) || !private_directory(directory_)) return std::nullopt;
  auto lock_path = (directory_ / id).native();
  const int lock = open(lock_path.c_str(), O_RDWR | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
  if (lock < 0) return std::nullopt;
  RecoveryLease lease(std::move(lock_path), lock);
  struct stat info{};
  if (fstat(lock, &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != geteuid() ||
      flock(lock, LOCK_EX | LOCK_NB) != 0) return std::nullopt;
  // Another process can finish deleting a claimed snapshot before releasing its lock.
  const auto path = lease.lock_path_ + ".draft";
  if (lstat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != geteuid()) return std::nullopt;
  return lease;
}

std::vector<RecoveryEntry> RecoveryStore::list() const {
  std::vector<RecoveryEntry> entries;
  if (!private_directory(directory_)) return entries;
  fs::DirectoryListing files;
  if (fs::list_directory(directory_.native(), files) != PLAINROOT_CORE_FS_OK) return entries;
  for (std::size_t index = 0; index < files.size(); ++index) {
    fs::Entry file;
    if (files.get(index, file) != PLAINROOT_CORE_FS_OK || file.kind != PLAINROOT_CORE_FS_ENTRY_REGULAR_FILE ||
        !file.name.ends_with(".draft")) continue;
    const auto id = file.name.substr(0, file.name.size() - 6);
    const auto lease = claim(id);
    const auto draft = lease ? lease->read() : std::nullopt;
    if (!draft) continue;
    struct stat info{};
    if (lstat((directory_ / file.name).c_str(), &info) != 0) continue;
    entries.push_back({std::string(id), draft->path, info.st_mtime});
  }
  std::ranges::sort(entries, [](const auto& left, const auto& right) {
    return std::tie(left.modified, left.id) > std::tie(right.modified, right.id);
  });
  return entries;
}

}  // namespace plainroot::designer
