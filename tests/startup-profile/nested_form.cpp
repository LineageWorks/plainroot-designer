#include "native_context.hpp"
#include "nested_view.hpp"

#include <plainroot/toolkit_lua/toolkit_lua.h>

#include <array>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace {

using Widget = plainroot_ui_widget;

void require(bool success) {
  if (!success) throw std::runtime_error("Could not construct the nested form");
}

Widget* attach(Widget* parent, Widget* child) {
  if (child && plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return child;
  if (child) (void)plainroot_ui_widget_destroy_subtree_v1(child);
  throw std::runtime_error("Could not attach a nested form control");
}

struct Volume {
  Widget* slider = nullptr;
  Widget* stepper = nullptr;
  bool updating = false;

  static void changed(void* data, Widget* source) {
    auto& volume = *static_cast<Volume*>(data);
    if (volume.updating) return;
    double value = 0;
    volume.updating = true;
    if (source == volume.slider &&
        plainroot_ui_slider_get_value_v1(volume.slider, &value) == PLAINROOT_UI_RESULT_OK)
      (void)plainroot_ui_number_stepper_set_value_v1(volume.stepper, value);
    if (source == volume.stepper &&
        plainroot_ui_number_stepper_get_value_v1(volume.stepper, &value) == PLAINROOT_UI_RESULT_OK)
      (void)plainroot_ui_slider_set_value_v1(volume.slider, value);
    volume.updating = false;
  }
};

void make_handwritten(plainroot_ui_context* context, Widget* root, Volume& volume) {
  const auto column = [context](float gap, float flex) {
    return plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, gap, flex);
  };
  const auto row = [context](float gap, float flex) {
    return plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_HORIZONTAL, gap, flex);
  };
  const auto label = [context](Widget* parent, std::string_view text) {
    attach(parent, plainroot_ui_label_create_v1(context, text.data(), text.size(),
                                              PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0));
  };
  auto* responsive = attach(root, plainroot_ui_responsive_view_create_v1(context, 0));
  auto* compact = attach(responsive, column(0, 1));
  label(attach(compact, column(8, 0)), "Compact heading");
  const plainroot_ui_responsive_rule_v1 rule{sizeof(rule), 0, 0, PLAINROOT_UI_RESPONSIVE_MAX_WIDTH,
                                             0, 600, 0, 0};
  require(plainroot_ui_responsive_view_add_rule_v1(responsive, compact, &rule) == PLAINROOT_UI_RESULT_OK);

  auto* wide = attach(responsive, column(0, 1));
  auto* headings = attach(wide, row(24, 0));
  label(headings, "Wide heading");
  label(headings, "Wide details");
  require(plainroot_ui_responsive_view_set_default_v1(responsive, wide) == PLAINROOT_UI_RESULT_OK);

  auto* inset = attach(root, plainroot_ui_padding_create_v1(context, 16, 16, 16, 16, 0));
  auto* form = attach(inset, plainroot_ui_adaptive_grid_create_v1(context, 160, 2, 8, 8, 0));
  label(form, "Name");
  label(form, "Preferences");
  volume.slider = attach(form, plainroot_ui_slider_create_v1(
      context, "Volume", 6, 0, 1, 0.25, 0.5, 0, Volume::changed, &volume));
  volume.stepper = attach(form, plainroot_ui_number_stepper_create_v1(
      context, "Volume adjustment", 17, 0, 1, 0.25, 0.5, 0, Volume::changed, &volume));
  auto* required = attach(form, plainroot_ui_form_field_create_v1(
      context, "Session name", 12, nullptr, 0, 8, 0));
  auto* input = attach(required, plainroot_ui_text_field_create_v1(
      context, "", 0, "", 0, 2048, 0, nullptr, nullptr));
  require(plainroot_ui_widget_set_accessible_name_v1(input, "Session name", 12) ==
          PLAINROOT_UI_RESULT_OK);

  auto* notes = attach(root, plainroot_ui_vertical_scroll_area_create_v1(context, 0, 0, 1));
  label(notes, "Scrollable note");
  auto* summary = attach(root, plainroot_ui_grid_create_v1(context, 2, 14, 20, 0));
  for (auto title : {"Summary one", "Summary two", "Summary three"}) label(summary, title);
  auto* topics = attach(root, plainroot_ui_wrap_create_v1(context, 16, 18, 0));
  label(topics, "Alpha WWWWWWWWWWWWWWWWWW");
  label(topics, "Beta WWWWWWWWWWWWWWWWWW");
  auto* actions = attach(root, plainroot_ui_adaptive_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, PLAINROOT_UI_AXIS_HORIZONTAL, 600, 24, 0));
  for (std::string_view title : {"First control", "Second control"})
    attach(actions, plainroot_ui_button_create_v1(
        context, title.data(), title.size(), 0, [](void*, Widget*) {}, nullptr));
}

void run(plainroot_toolkit_application* app, std::string_view variant, const char* lua_path) {
  using Context = std::unique_ptr<plainroot_ui_context, decltype(&plainroot_ui_context_destroy)>;
  using Window = std::unique_ptr<plainroot_toolkit_window, decltype(&plainroot_toolkit_window_destroy)>;
  const auto destroy_lua = [](plainroot_toolkit_lua_view* view) {
    (void)plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0);
  };
  Volume volume;
  plainroot_generated_view::Host host{};
  Context context(plainroot::designer::create_context("en", PLAINROOT_UI_TEXT_LTR),
                  plainroot_ui_context_destroy);
  require(context != nullptr);
  std::unique_ptr<plainroot_toolkit_lua_view, decltype(destroy_lua)> view(nullptr, destroy_lua);
  std::array<char, 512> error{};
  Widget* root = variant == "cpp" ? plainroot_generated_view::create(context.get(), host)
      : plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL,
                                   variant == "lua" ? 0 : 12, 1);
  require(root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK);
  if (variant == "handwritten") make_handwritten(context.get(), root, volume);
  if (variant == "lua") {
    plainroot_toolkit_lua_view_options_v1 options{};
    options.struct_size = sizeof(options);
    options.action = [](void*, const char*, std::uint32_t) {};
    plainroot_toolkit_lua_view* raw = nullptr;
    if (plainroot_toolkit_lua_view_create_v1(context.get(), root, lua_path, &options, &raw,
                                            error.data(), error.size()) !=
        PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      throw std::runtime_error(error.data());
    view.reset(raw);
    // The adapter mounts the view in a host, so give its root the same
    // remaining space as the directly mounted native roots.
    require(plainroot_ui_widget_set_flex_v1(plainroot_toolkit_lua_view_get_root_v1(view.get()), 1) ==
            PLAINROOT_UI_RESULT_OK);
  }

  plainroot_toolkit_window_options_v1 options{};
  options.struct_size = sizeof(options);
  options.title = "Nested form";
  options.app_id = "org.plainroot.Designer.NestedFormProfile";
  options.initial_width = 1366;
  options.initial_height = 768;
  options.ui_context = context.get();
  plainroot_toolkit_window* raw = nullptr;
  if (plainroot_toolkit_window_create_v1(app, &options, nullptr, nullptr, &raw,
                                       error.data(), error.size()) != PLAINROOT_TOOLKIT_RESULT_OK)
    throw std::runtime_error(error.data());
  Window window(raw, plainroot_toolkit_window_destroy);
  if (plainroot_toolkit_application_run_v1(app, error.data(), error.size()) != PLAINROOT_TOOLKIT_RESULT_OK)
    throw std::runtime_error(error.data());
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  const std::string_view variant = argv[1];
  if ((variant != "cpp" && variant != "handwritten" && variant != "lua") ||
      argc != (variant == "lua" ? 3 : 2)) return 2;
  using Application = std::unique_ptr<plainroot_toolkit_application,
                                     decltype(&plainroot_toolkit_application_destroy)>;
  std::array<char, 512> error{};
  plainroot_toolkit_application_options_v1 options{};
  options.struct_size = sizeof(options);
  const Application app(plainroot_toolkit_application_create_v1(&options, error.data(), error.size()),
                        plainroot_toolkit_application_destroy);
  if (!app) {
    std::fprintf(stderr, "%s\n", error.data());
    return 1;
  }
  try {
    run(app.get(), variant, argc == 3 ? argv[2] : nullptr);
    return 0;
  } catch (const std::exception& failure) {
    std::fprintf(stderr, "%s\n", failure.what());
    return 1;
  }
}
