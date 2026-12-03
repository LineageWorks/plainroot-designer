#include <plainroot/gfx/vulkan.h>
#include <plainroot/toolkit/toolkit.h>
#include <plainroot/ui/accessibility.h>
#include <plainroot/ui/tree.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <limits>
#include <string_view>
#include <sys/resource.h>
#include <time.h>

namespace {

constexpr std::string_view edited_label = "Appearance options";

struct Profile {
  plainroot_toolkit_application* application = nullptr;
  plainroot_ui_context* context = nullptr;
  const plainroot_ui_widget* root = nullptr;
  std::int64_t apply_time_ns = 0;
  std::uint64_t previous_frame = 0;
  std::atomic<std::int64_t> emitted_ns{0};
  std::int64_t emit_duration_ns = 0;
  std::int64_t submit_duration_ns = 0;
  std::int64_t display_duration_ns = 0;
  bool measure_display = false;
  bool apply_pending = false;
  bool submitted = false;
  const char* display_failure = nullptr;
} profile;

void require(bool condition, const char* message) {
  if (condition) return;
  std::fprintf(stderr, "Edit benchmark: %s\n", message);
  std::exit(1);
}

plainroot_ui_widget* find_widget(const plainroot_ui_widget* widget, std::string_view name, std::uint32_t role) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK &&
      info.role == role && (info.state & PLAINROOT_UI_WIDGET_STATE_SHOWING) && info.name_utf8 &&
      std::string_view(info.name_utf8, info.name_length) == name) return const_cast<plainroot_ui_widget*>(widget);

  std::size_t count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(widget, &count) != PLAINROOT_UI_RESULT_OK) return nullptr;
  for (std::size_t index = 0; index < count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(widget, index, &child) == PLAINROOT_UI_RESULT_OK)
      if (auto* found = find_widget(child, name, role)) return found;
  }
  return nullptr;
}

void activate(plainroot_ui_widget* widget, const char* operation) {
  require(widget && plainroot_ui_widget_accessibility_perform_action_v1(widget,
      PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) == PLAINROOT_UI_RESULT_OK, operation);
}

void layout(plainroot_toolkit_window* window) {
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  require(plainroot_toolkit_window_get_content_bounds_v1(window, &bounds) == PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_ui_context_layout_v1(profile.context, &bounds) == PLAINROOT_UI_RESULT_OK, "layout the initial workspace");
}

std::int64_t monotonic_ns() {
  timespec now{};
  require(clock_gettime(CLOCK_MONOTONIC, &now) == 0, "read the measurement clock");
  return now.tv_sec * 1000000000LL + now.tv_nsec;
}

void apply_first_edit(void*, plainroot_toolkit_window* window) {
  require(plainroot_ui_context_get_accessibility_root_v1(profile.context, &profile.root) == PLAINROOT_UI_RESULT_OK,
      "find the accessibility root");
  activate(find_widget(profile.root, "Blueprint", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION), "open Blueprint");
  layout(window);
  auto* tree = find_widget(profile.root, "Outline", PLAINROOT_UI_WIDGET_TREE);
  require(tree && plainroot_ui_tree_set_selected_v1(tree, 1) == PLAINROOT_UI_RESULT_OK, "select Appearance");
  activate(find_widget(profile.root, "Inspect selection", PLAINROOT_UI_WIDGET_BUTTON), "open Properties");
  activate(find_widget(profile.root, "Preview", PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION), "return to Preview");
  layout(window);

  plainroot_toolkit_window_state_v1 window_state{};
  window_state.struct_size = sizeof(window_state);
  require(plainroot_toolkit_window_get_state(window, &window_state) == PLAINROOT_TOOLKIT_RESULT_OK,
      "read window size and scale");
  std::printf("edit_viewport %u %u %.2f\n", window_state.width, window_state.height, window_state.scale);
  std::fflush(stdout);
  auto* field = find_widget(profile.root, "Widget label", PLAINROOT_UI_WIDGET_TEXT_FIELD);
  require(field && plainroot_ui_widget_set_text_v1(field, edited_label.data(), edited_label.size()) ==
      PLAINROOT_UI_RESULT_OK, "set the draft label");
  auto* apply = find_widget(profile.root, "Apply properties", PLAINROOT_UI_WIDGET_BUTTON);
  if (profile.measure_display) {
    if (window_state.flags & PLAINROOT_TOOLKIT_WINDOW_PRESENTATION_FEEDBACK_AVAILABLE) {
      profile.previous_frame = plainroot_toolkit_window_last_frame_sequence_v1(window);
    } else {
      profile.display_failure = "unavailable";
    }
  }
  profile.apply_pending = true;
  profile.apply_time_ns = monotonic_ns();
  activate(apply, "apply the draft label");
}

void finish_measurement() {
  if (!profile.submitted) return;
  if (profile.measure_display) {
    if (profile.display_failure) {
      std::printf("edit_display %s\n", profile.display_failure);
    } else if (profile.display_duration_ns > 0) {
      std::printf("edit_display %.3f\n", profile.display_duration_ns / 1000000.0);
    } else {
      return;
    }
    std::fflush(stdout);
  }
  plainroot_toolkit_application_quit(profile.application);
}

void presented_edit(void*, plainroot_toolkit_window*, const plainroot_toolkit_presentation_feedback_v1* feedback) {
  if (!profile.apply_time_ns || profile.apply_pending || feedback->frame_sequence <= profile.previous_frame ||
      profile.display_duration_ns || profile.display_failure) return;
  if (feedback->outcome != PLAINROOT_TOOLKIT_PRESENTATION_PRESENTED) {
    profile.display_failure = "discarded";
  } else if (feedback->clock_id != CLOCK_MONOTONIC) {
    profile.display_failure = "unsupported-clock";
  } else {
    constexpr auto nanoseconds_per_second = 1000000000LL;
    const auto seconds = (static_cast<std::uint64_t>(feedback->seconds_high) << 32) | feedback->seconds_low;
    const auto max_seconds = (std::numeric_limits<std::int64_t>::max() - feedback->nanoseconds) / nanoseconds_per_second;
    if (feedback->nanoseconds < nanoseconds_per_second && seconds <= static_cast<std::uint64_t>(max_seconds)) {
      const auto timestamp = static_cast<std::int64_t>(seconds) * nanoseconds_per_second + feedback->nanoseconds;
      profile.display_duration_ns = timestamp - profile.apply_time_ns;
    }
    if (profile.display_duration_ns <= 0) profile.display_failure = "invalid-timestamp";
  }
  finish_measurement();
}

void report_edit(void*) {
  rusage usage{};
  require(getrusage(RUSAGE_SELF, &usage) == 0, "read peak RSS");
  std::printf("edit_frame %.3f %.3f %ld\n", profile.emit_duration_ns / 1000000.0,
      profile.submit_duration_ns / 1000000.0, usage.ru_maxrss);
  std::fflush(stdout);
  profile.submitted = true;
  finish_measurement();
}

}  // namespace

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_window_create_v1(
    plainroot_toolkit_application* application, const plainroot_toolkit_window_options_v1* options,
    plainroot_toolkit_window_close_fn close_requested, void* user_data,
    plainroot_toolkit_window** window, char* error, std::size_t capacity) {
  const auto create = reinterpret_cast<decltype(&plainroot_toolkit_window_create_v1)>(
      dlsym(RTLD_NEXT, "plainroot_toolkit_window_create_v1"));
  require(create, "resolve the Toolkit window constructor");
  const auto result = create(application, options, close_requested, user_data, window, error, capacity);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) return result;
  profile.application = application;
  profile.context = options->ui_context;
  profile.measure_display = std::getenv("PLAINROOT_DESIGNER_MEASURE_DISPLAY") != nullptr;
  if (profile.measure_display)
    require(plainroot_toolkit_window_set_presentation_callback_v1(*window, presented_edit, nullptr) ==
        PLAINROOT_TOOLKIT_RESULT_OK, "listen for compositor display feedback");
  require(plainroot_toolkit_window_set_first_frame_callback_v1(*window, apply_first_edit, nullptr) == PLAINROOT_TOOLKIT_RESULT_OK,
      "wait for the window before applying the first edit");
  return result;
}

extern "C" plainroot_ui_result_v1 plainroot_ui_context_emit_v2(
    plainroot_ui_context* context, plainroot_render_command_list_v2* commands, std::uint32_t flags) {
  static const auto emit = reinterpret_cast<decltype(&plainroot_ui_context_emit_v2)>(
      dlsym(RTLD_NEXT, "plainroot_ui_context_emit_v2"));
  require(emit, "resolve UI frame emission");
  const auto result = emit(context, commands, flags);
  if (context == profile.context && profile.apply_pending && result == PLAINROOT_UI_RESULT_OK) {
    const auto emitted = monotonic_ns();
    const auto* rendered = find_widget(profile.root, "Rendered design", PLAINROOT_UI_WIDGET_SCROLL_AREA);
    require(find_widget(rendered, edited_label, PLAINROOT_UI_WIDGET_LABEL), "find the edited label in Preview");
    profile.emit_duration_ns = emitted - profile.apply_time_ns;
    profile.apply_pending = false;
    profile.emitted_ns.store(emitted, std::memory_order_release);
  }
  return result;
}

extern "C" int plainroot_gfx_vulkan_renderer_render_frame_with_result_v1(
    plainroot_gfx_vulkan_renderer* renderer, plainroot_gfx_vulkan_frame_result_v1* frame,
    char* error, std::size_t capacity) {
  static const auto render = reinterpret_cast<decltype(&plainroot_gfx_vulkan_renderer_render_frame_with_result_v1)>(
      dlsym(RTLD_NEXT, "plainroot_gfx_vulkan_renderer_render_frame_with_result_v1"));
  require(render, "resolve Vulkan frame rendering");
  // Capture the emit marker when this render begins. The initial frame completes
  // before the edit, so the first render after the marker contains the edit.
  const auto emitted = profile.emitted_ns.load(std::memory_order_acquire);
  const int result = render(renderer, frame, error, capacity);
  if (emitted && result && (frame->flags & PLAINROOT_GFX_VULKAN_FRAME_RESULT_PRESENTED)) {
    profile.emitted_ns.store(0, std::memory_order_relaxed);
    profile.submit_duration_ns = profile.emit_duration_ns + monotonic_ns() - emitted;
    require(plainroot_toolkit_application_post_v1(profile.application, report_edit, nullptr, nullptr) ==
        PLAINROOT_TOOLKIT_RESULT_OK, "report the accepted presentation request");
  }
  return result;
}
