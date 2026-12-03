#include <plainroot/gfx/vulkan.h>
#include <plainroot/render/text.h>
#include <plainroot/toolkit/toolkit.h>
#include <plainroot/ui/accessibility.h>
#include <plainroot/ui/tree.h>
#include <plainroot/wayland/wayland.h>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <limits>
#include <string_view>
#include <sys/resource.h>
#include <time.h>
#include <utility>
#include <vector>

namespace {

constexpr std::string_view edited_label = "Appearance options";

struct Presentation {
  plainroot_toolkit_presentation_feedback_v1 feedback;
  std::int64_t received_ns;
};

struct Profile {
  plainroot_toolkit_application* application = nullptr;
  plainroot_ui_context* context = nullptr;
  const plainroot_ui_widget* root = nullptr;
  std::int64_t apply_time_ns = 0;
  std::int64_t raw_apply_time_ns = 0;
  std::uint64_t previous_frame = 0;
  std::uint64_t edited_frame = 0;
  std::atomic<std::int64_t> emitted_ns{0};
  std::atomic<bool> accepted_edit{false};
  std::int64_t emit_duration_ns = 0;
  std::int64_t submit_duration_ns = 0;
  std::vector<Presentation> pending_feedback;
  bool measure_display = false;
  bool apply_pending = false;
  bool submitted = false;
  bool finished = false;
  const char* display_failure = nullptr;
} profile;

thread_local bool rendering_edit = false;

void require(bool condition, const char* message) {
  if (condition) return;
  std::fprintf(stderr, "Edit benchmark: %s\n", message);
  std::exit(1);
}

std::uint32_t window_dimension(std::string_view text) {
  std::uint32_t value = 0;
  const char* end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, value);
  require(result.ec == std::errc{} && result.ptr == end && value > 0 &&
      value <= std::numeric_limits<std::int32_t>::max(), "read the requested logical window dimension");
  return value;
}

plainroot_ui_widget* find_widget(const plainroot_ui_widget* widget, std::string_view name,
                                std::uint32_t role, bool only_showing = true) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK &&
      info.role == role && (!only_showing || (info.state & PLAINROOT_UI_WIDGET_STATE_SHOWING)) && info.name_utf8 &&
      std::string_view(info.name_utf8, info.name_length) == name) return const_cast<plainroot_ui_widget*>(widget);

  std::size_t count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(widget, &count) != PLAINROOT_UI_RESULT_OK) return nullptr;
  for (std::size_t index = 0; index < count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(widget, index, &child) == PLAINROOT_UI_RESULT_OK)
      if (auto* found = find_widget(child, name, role, only_showing)) return found;
  }
  return nullptr;
}

void activate(plainroot_ui_widget* widget, const char* operation) {
  require(widget && plainroot_ui_widget_accessibility_perform_action_v1(widget,
      PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) == PLAINROOT_UI_RESULT_OK, operation);
}

bool contains_edit(const plainroot_render_command_list_v2* commands) {
  for (std::size_t index = 0; index < plainroot_render_command_list_v2_count(commands); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    command.base.struct_size = sizeof(command.base);
    if (!plainroot_render_command_list_v2_get(commands, index, &command) || !command.layout) continue;
    std::uint32_t length = 0;
    const char* text = plainroot_render_text_layout_utf8(command.layout, &length);
    if (text && std::string_view(text, length) == edited_label) return true;
  }
  return false;
}

void layout(plainroot_toolkit_window* window) {
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  require(plainroot_toolkit_window_get_content_bounds_v1(window, &bounds) == PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_ui_context_layout_v1(profile.context, &bounds) == PLAINROOT_UI_RESULT_OK, "layout the initial workspace");
}

std::int64_t clock_ns(clockid_t clock) {
  timespec now{};
  require(clock_gettime(clock, &now) == 0, "read the measurement clock");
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
  if (!apply) {
    auto* clipped = find_widget(profile.root, "Apply properties", PLAINROOT_UI_WIDGET_BUTTON, false);
    require(clipped && plainroot_ui_widget_accessibility_perform_action_v1(clipped,
        PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) == PLAINROOT_UI_RESULT_OK, "scroll Apply properties into view");
    layout(window);
    apply = find_widget(profile.root, "Apply properties", PLAINROOT_UI_WIDGET_BUTTON);
  }
  if (profile.measure_display) {
    if (window_state.flags & PLAINROOT_TOOLKIT_WINDOW_PRESENTATION_FEEDBACK_AVAILABLE) {
      profile.previous_frame = plainroot_toolkit_window_last_frame_sequence_v1(window);
    } else {
      profile.display_failure = "unavailable";
    }
  }
  profile.apply_pending = true;
  if (profile.measure_display && !profile.display_failure) profile.raw_apply_time_ns = clock_ns(CLOCK_MONOTONIC_RAW);
  profile.apply_time_ns = clock_ns(CLOCK_MONOTONIC);
  activate(apply, "apply the draft label");
}

void report_display(const Presentation& presentation) {
  const auto& feedback = presentation.feedback;
  std::printf("edit_presentation %llu\n", static_cast<unsigned long long>(feedback.frame_sequence));
  if (feedback.outcome != PLAINROOT_TOOLKIT_PRESENTATION_PRESENTED) {
    std::puts("edit_display discarded");
  } else if (!presentation.received_ns) {
    std::puts("edit_display unsupported-clock");
  } else {
    const auto apply = feedback.clock_id == CLOCK_MONOTONIC_RAW ? profile.raw_apply_time_ns : profile.apply_time_ns;
    std::printf("edit_display_clock %s\n", feedback.clock_id == CLOCK_MONOTONIC_RAW ? "monotonic-raw" : "monotonic");
    constexpr auto nanoseconds_per_second = 1000000000LL;
    const auto seconds = (static_cast<std::uint64_t>(feedback.seconds_high) << 32) | feedback.seconds_low;
    const auto max_seconds = (std::numeric_limits<std::int64_t>::max() - feedback.nanoseconds) / nanoseconds_per_second;
    if (feedback.nanoseconds < nanoseconds_per_second && seconds <= static_cast<std::uint64_t>(max_seconds)) {
      const auto timestamp = static_cast<std::int64_t>(seconds) * nanoseconds_per_second + feedback.nanoseconds;
      if (timestamp > apply && timestamp <= presentation.received_ns) {
        std::printf("edit_presentation_mode %u 0x%x\n", feedback.refresh_nanoseconds, feedback.flags);
        std::printf("edit_display %.3f\n", (timestamp - apply) / 1000000.0);
        std::printf("edit_feedback_received %.3f\n", (presentation.received_ns - apply) / 1000000.0);
        return;
      }
    }
    std::puts("edit_display invalid-timestamp");
  }
}

void finish_measurement() {
  if (!profile.submitted || profile.finished) return;
  if (profile.measure_display) {
    if (profile.display_failure) {
      std::printf("edit_display %s\n", profile.display_failure);
    } else {
      const auto found = std::ranges::find(profile.pending_feedback, profile.edited_frame,
          [](const Presentation& presentation) { return presentation.feedback.frame_sequence; });
      if (found == profile.pending_feedback.end()) return;
      report_display(*found);
    }
    std::fflush(stdout);
  }
  profile.finished = true;
  plainroot_toolkit_application_quit(profile.application);
}

void presented_edit(void*, plainroot_toolkit_window*, const plainroot_toolkit_presentation_feedback_v1* feedback) {
  if (!profile.apply_time_ns || profile.finished || feedback->frame_sequence <= profile.previous_frame ||
      profile.display_failure || (profile.edited_frame && feedback->frame_sequence != profile.edited_frame)) return;

  // Wayland can deliver feedback before Toolkit processes the renderer's completion.
  const auto clock = feedback->clock_id;
  const bool supported_clock = clock == CLOCK_MONOTONIC || clock == CLOCK_MONOTONIC_RAW;
  profile.pending_feedback.push_back({*feedback, supported_clock ? clock_ns(static_cast<clockid_t>(clock)) : 0});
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
  plainroot_toolkit_window_options_v1 profile_options{};
  if (const char* requested = std::getenv("PLAINROOT_DESIGNER_MEASURE_SIZE")) {
    const std::string_view dimensions(requested);
    const auto separator = dimensions.find('x');
    require(separator != std::string_view::npos, "read the requested WIDTHxHEIGHT");
    profile_options = *options;
    profile_options.initial_width = window_dimension(dimensions.substr(0, separator));
    profile_options.initial_height = window_dimension(dimensions.substr(separator + 1));
    options = &profile_options;
  }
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
    const auto emitted = clock_ns(CLOCK_MONOTONIC);
    const auto* rendered = find_widget(profile.root, "Rendered design", PLAINROOT_UI_WIDGET_SCROLL_AREA);
    require(find_widget(rendered, edited_label, PLAINROOT_UI_WIDGET_LABEL), "find the edited label in Preview");
    require(contains_edit(commands), "find the edited label in the emitted commands");
    profile.emit_duration_ns = emitted - profile.apply_time_ns;
    profile.apply_pending = false;
    profile.emitted_ns.store(emitted, std::memory_order_release);
  }
  return result;
}

extern "C" int plainroot_gfx_vulkan_renderer_submit_frame_v2(
    plainroot_gfx_vulkan_renderer* renderer, const plainroot_gfx_vulkan_frame_v2* frame,
    char* error, std::size_t capacity) {
  static const auto submit = reinterpret_cast<decltype(&plainroot_gfx_vulkan_renderer_submit_frame_v2)>(
      dlsym(RTLD_NEXT, "plainroot_gfx_vulkan_renderer_submit_frame_v2"));
  require(submit, "resolve asynchronous frame submission");
  rendering_edit = profile.emitted_ns.load(std::memory_order_acquire) && contains_edit(frame->commands);
  return submit(renderer, frame, error, capacity);
}

extern "C" int plainroot_gfx_vulkan_renderer_render_frame_with_result_v1(
    plainroot_gfx_vulkan_renderer* renderer, plainroot_gfx_vulkan_frame_result_v1* frame,
    char* error, std::size_t capacity) {
  static const auto render = reinterpret_cast<decltype(&plainroot_gfx_vulkan_renderer_render_frame_with_result_v1)>(
      dlsym(RTLD_NEXT, "plainroot_gfx_vulkan_renderer_render_frame_with_result_v1"));
  require(render, "resolve Vulkan frame rendering");
  const bool edited = std::exchange(rendering_edit, false);
  const int result = render(renderer, frame, error, capacity);
  if (edited && result && (frame->flags & PLAINROOT_GFX_VULKAN_FRAME_RESULT_PRESENTED)) {
    const auto accepted = clock_ns(CLOCK_MONOTONIC);
    const auto emitted = profile.emitted_ns.exchange(0, std::memory_order_acq_rel);
    profile.submit_duration_ns = profile.emit_duration_ns + accepted - emitted;
    if (profile.measure_display) profile.accepted_edit.store(true, std::memory_order_release);
    require(plainroot_toolkit_application_post_v1(profile.application, report_edit, nullptr, nullptr) ==
        PLAINROOT_TOOLKIT_RESULT_OK, "report the accepted presentation request");
  }
  return result;
}

extern "C" int plainroot_wayland_window_mark_frame_committed_v1(
    plainroot_wayland_window* window, std::uint64_t sequence) {
  static const auto commit = reinterpret_cast<decltype(&plainroot_wayland_window_mark_frame_committed_v1)>(
      dlsym(RTLD_NEXT, "plainroot_wayland_window_mark_frame_committed_v1"));
  require(commit, "resolve Wayland frame commitment");
  const int result = commit(window, sequence);
  // Toolkit records the committed sequence after collecting the renderer result.
  if (result && profile.accepted_edit.exchange(false, std::memory_order_acquire)) {
    profile.edited_frame = sequence;
    finish_measurement();
  }
  return result;
}
