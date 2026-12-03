#include "recovery_store.hpp"

#include <fstream>
#include <iostream>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace plainroot::designer;

int main() {
  char directory[] = "/tmp/plainroot-recovery-test.XXXXXX";
  if (!mkdtemp(directory)) return 1;
  struct Cleanup {
    std::filesystem::path path;
    ~Cleanup() {
      std::error_code error;
      std::filesystem::remove_all(path, error);
    }
  } cleanup{directory};
  const auto path = cleanup.path / "designer" / "recovery";
  const RecoveryStore store(path);
  const RecoveryDraft draft{"/tmp/design\n\xff.json", "original bytes", "new contents\né", "settings", 42};

  // Keep one window open while another writes and is terminated without cleanup.
  auto live = store.create();
  if (!live || !live->write(draft) || !store.list().empty()) {
    std::cerr << "A live draft must be hidden from another recovery session\n";
    return 1;
  }
  const auto child = fork();
  if (child == 0) {
    auto copy = store.create();
    _exit(copy && copy->write(draft) ? 0 : 1);
  }
  int status = 0;
  if (child < 0 || waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status) != 0) return 1;
  const auto entries = store.list();
  if (entries.size() != 1 || entries.front().path != draft.path) return 1;
  const auto& id = entries.front().id;
  const auto stored_file = path / (id + ".draft");
  struct stat info{};
  if (lstat(stored_file.c_str(), &info) != 0 || (info.st_mode & 0777) != 0600) return 1;

  auto abandoned = store.claim(id);
  auto invalid = draft;
  invalid.path = "relative.json";
  if (!abandoned || abandoned->read() != draft || store.claim(id) || !store.list().empty() ||
      abandoned->write(invalid) || abandoned->read() != draft) {
    std::cerr << "A claimed draft must round-trip and retain its previous snapshot after a rejected write\n";
    return 1;
  }
  if (!abandoned->erase() || store.claim(id) || !store.list().empty()) return 1;

  live.reset();
  const auto left = store.list();
  if (left.size() != 1) return 1;
  std::ofstream(path / (left.front().id + ".draft"), std::ios::binary | std::ios::trunc) << "truncated";
  const bool listed = !store.list().empty();
  const auto truncated = store.claim(left.front().id);
  if (listed || store.claim("../outside") || !truncated || truncated->read()) {
    std::cerr << "Truncated records must stay out of the recovery list\n";
    return 1;
  }
  return 0;
}
