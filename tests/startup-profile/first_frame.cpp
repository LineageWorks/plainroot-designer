#include <plainroot/toolkit/toolkit.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <sys/resource.h>
#include <time.h>

namespace {

void measure(void* data, plainroot_toolkit_window* window) {
  const char* start_ns = std::getenv("PLAINROOT_PROFILE_START_NS");
  if (!start_ns) return;
  char* end = nullptr;
  errno = 0;
  const auto start = std::strtoll(start_ns, &end, 10);
  timespec now{};
  rusage usage{};
  plainroot_toolkit_window_state_v1 state{};
  state.struct_size = sizeof(state);
  if (errno || end == start_ns || *end ||
      clock_gettime(CLOCK_MONOTONIC, &now) || getrusage(RUSAGE_SELF, &usage) ||
      plainroot_toolkit_window_get_state(window, &state) != PLAINROOT_TOOLKIT_RESULT_OK)
    std::abort();
  const auto finish = now.tv_sec * 1000000000LL + now.tv_nsec;
  std::printf("first_frame %.3f %ld %u %u %.2f\n",
              (finish - start) / 1000000.0, usage.ru_maxrss,
              state.width, state.height, state.scale);
  std::fflush(stdout);
  if (!std::getenv("PLAINROOT_PROFILE_HOLD"))
    plainroot_toolkit_application_quit(static_cast<plainroot_toolkit_application*>(data));
}

}  // namespace

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_window_create_v1(
    plainroot_toolkit_application* application, const plainroot_toolkit_window_options_v1* options,
    plainroot_toolkit_window_close_fn close_requested, void* user_data,
    plainroot_toolkit_window** window, char* error, std::size_t capacity) {
  const auto create = reinterpret_cast<decltype(&plainroot_toolkit_window_create_v1)>(
      dlsym(RTLD_NEXT, "plainroot_toolkit_window_create_v1"));
  if (!create) std::abort();
  const auto result = create(application, options, close_requested, user_data, window, error, capacity);
  if (result == PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_window_set_first_frame_callback_v1(*window, measure, application) !=
          PLAINROOT_TOOLKIT_RESULT_OK)
    std::abort();
  return result;
}
