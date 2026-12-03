#pragma once

#include "design_document.hpp"

#include <ctime>
#include <filesystem>
#include <utility>

namespace plainroot::designer {

struct RecoveryDraft {
  std::string path;
  std::string baseline;
  std::string contents;
  std::string view;
  NodeId selection = 0;
  bool operator==(const RecoveryDraft&) const = default;
};

struct RecoveryEntry {
  std::string id;
  std::string path;
  std::time_t modified;
};

class RecoveryLease {
 public:
  ~RecoveryLease();
  RecoveryLease(RecoveryLease&& other) noexcept;
  RecoveryLease(const RecoveryLease&) = delete;
  RecoveryLease& operator=(const RecoveryLease&) = delete;

  std::optional<RecoveryDraft> read() const;
  bool write(const RecoveryDraft& draft) const;
  bool erase() const;

 private:
  friend class RecoveryStore;
  RecoveryLease(std::string path, int lock);
  std::string lock_path_;
  int lock_;
};

class RecoveryStore {
 public:
  explicit RecoveryStore(std::filesystem::path directory) : directory_(std::move(directory)) {}
  static std::filesystem::path default_directory();

  std::optional<RecoveryLease> create() const;
  std::optional<RecoveryLease> claim(std::string_view id) const;
  std::vector<RecoveryEntry> list() const;

 private:
  std::filesystem::path directory_;
};

}  // namespace plainroot::designer
