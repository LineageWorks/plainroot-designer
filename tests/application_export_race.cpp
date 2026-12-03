#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>

// Introduce an edit after the last pre-publication comparison. The exporter
// must restore the displaced generation, including this edit.
extern "C" int renameat2(int old_parent, const char* old_name, int parent, const char* name, unsigned mode) noexcept {
  static bool injected = false;
  const auto publish = reinterpret_cast<decltype(&renameat2)>(dlsym(RTLD_NEXT, "renameat2"));
  if (!publish) _exit(125);
  if (mode == RENAME_EXCHANGE && !injected) {
    injected = true;
    const bool single_view = std::strcmp(old_name, "source") == 0;
    const int directory = single_view ? parent : openat(parent, name, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    const int file = openat(directory, single_view ? name : "application.hpp", O_WRONLY | O_TRUNC | O_CLOEXEC);
    constexpr char edit[] = "// edited during export\n";
    if (file < 0 || write(file, edit, sizeof(edit) - 1) != sizeof(edit) - 1 || close(file) != 0)
      _exit(125);
    if (!single_view) (void)close(directory);
  }
  return publish(old_parent, old_name, parent, name, mode);
}
