#include "application_fixture.hpp"
#include "designer_ui_helpers.hpp"
#include "ui_fixture.hpp"

#include <plainroot/render/canvas.hpp>
#include <plainroot/ui/mdviewer.h>
#include <plainroot/ui/tree.h>
#ifdef TEST_LUA_EXPORT
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <iostream>

namespace {

using namespace plainroot::designer;
namespace generated = plainroot_generated_view;

constexpr std::string_view slot_id = "document_region";
constexpr std::string_view draft_name = "Source draft";
constexpr std::string_view markdown_heading = "Workspace notes";
constexpr std::string_view canvas_name = "Diagram preview";
constexpr std::string_view tabs_name = "Document tabs";
constexpr std::string_view tree_name = "Workspace files";

plainroot_ui_tree_node_v1 tree_row(std::uint64_t id, std::uint64_t parent, std::string_view title) {
  plainroot_ui_tree_node_v1 row{};
  row.struct_size = sizeof(row);
  row.id = id;
  row.parent_id = parent;
  row.label_utf8 = title.data();
  row.label_length = text_length(title);
  row.enabled = row.visible = row.selectable = 1;
  row.can_have_children = parent == 0;
  row.children_state = parent == 0 ? PLAINROOT_UI_TREE_CHILDREN_UNLOADED : PLAINROOT_UI_TREE_CHILDREN_LOADED;
  return row;
}

bool check(bool passed, const char* description) {
  if (!passed) std::cerr << description << '\n';
  return passed;
}

bool focus(plainroot_ui_widget* widget) {
  return widget && plainroot_ui_widget_accessibility_perform_action_v1(
      widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) == PLAINROOT_UI_RESULT_OK;
}

bool focused(const plainroot_ui_widget* widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK &&
      (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED);
}

struct Workbench {
  fixture::Context context = fixture::create_context();
  plainroot_ui_widget* root = nullptr;
  plainroot_ui_widget* slot = nullptr;
  WidgetOwner tabs = own_widget(nullptr);
  plainroot_ui_widget* editor = nullptr;
  plainroot_ui_widget* canvas = nullptr;
  plainroot_ui_widget* tree = nullptr;
  unsigned canvas_frames = 0;
  unsigned canvas_actions = 0;
  unsigned tree_loads = 0;
  unsigned workspace_actions = 0;

  void action(std::string_view command) {
    if (command == "route.settings") ++workspace_actions;
  }

  bool initialize() {
    if (!context) return false;
    root = plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
    return root && plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK;
  }

  bool add_tab(plainroot_ui_widget* owner, std::string_view title, plainroot_ui_widget* page) {
    auto content = own_widget(page);
    auto tab = own_widget(plainroot_ui_tab_create_v1(context.get(), title.data(), text_length(title)));
    return tab && add_child(tab.get(), content.release()) && add_child(owner, tab.release());
  }

  bool mount(plainroot_ui_widget* next_slot) {
    if (!next_slot || tabs) return false;
    slot = next_slot;
    auto group = own_widget(plainroot_ui_tabs_create_v1(context.get(), 1));
    if (!name_widget(group.get(), tabs_name)) return false;
    editor = plainroot_ui_text_area_create_v1(context.get(), "", 0, "", 0, 512, 5, 1, nullptr, nullptr);
    if (!add_tab(group.get(), "Editor", editor) || !name_widget(editor, draft_name)) return false;

    constexpr std::string_view note = "# Workspace notes\n\nExample project documentation.";
    plainroot_ui_widget* markdown = nullptr;
    if (plainroot_ui_mdviewer_create_v1(context.get(), note.data(), text_length(note),
          nullptr, &markdown) != PLAINROOT_UI_RESULT_OK || !add_tab(group.get(), "Markdown", markdown))
      return false;

    canvas = plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
    if (!add_tab(group.get(), "Canvas", canvas) || !name_widget(canvas, canvas_name) ||
        plainroot_ui_widget_set_minimum_size_v1(canvas, 0, 64) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_input_callbacks_v1(canvas,
            [](void* data, plainroot_ui_widget*, const plainroot_ui_event_v1* event, std::uint8_t* handled) {
              const bool activate = event->type == PLAINROOT_UI_EVENT_KEY_DOWN &&
                  event->key == PLAINROOT_UI_KEY_ENTER;
              if (activate) ++static_cast<Workbench*>(data)->canvas_actions;
              *handled = activate ? PLAINROOT_UI_EVENT_HANDLED : PLAINROOT_UI_EVENT_UNHANDLED;
              return PLAINROOT_UI_RESULT_OK;
            }, nullptr, nullptr, this) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_render_callback_v1(canvas,
            [](void* data, const plainroot_ui_rect_v1* bounds, const plainroot_ui_theme_v1*,
               plainroot_render_command_list_v2* commands) -> int {
              const plainroot::render::Rect area{bounds->x, bounds->y, bounds->width, bounds->height};
              plainroot::render::Canvas2D drawing(commands, area);
              if (!drawing.fill_rect(area, {0.25F, 0.38F, 0.75F, 1.0F}) || !drawing.finish()) return 0;
              ++static_cast<Workbench*>(data)->canvas_frames;
              return 1;
            }, this) != PLAINROOT_UI_RESULT_OK)
      return false;

    auto files = own_widget(plainroot_ui_tree_create_v1(context.get(), tree_name.data(), text_length(tree_name), 0,
        [](void* data, plainroot_ui_widget* widget, const plainroot_ui_tree_event_v1* event) {
          if (event->kind != PLAINROOT_UI_TREE_EVENT_CHILDREN_REQUESTED) return;
          const auto row = tree_row(2, event->node_id, "main.cpp");
          std::uint8_t accepted = 0;
          if (plainroot_ui_tree_complete_children_v1(widget, event->node_id, event->request_token, &row, 1,
                PLAINROOT_UI_TREE_CHILDREN_LOADED, nullptr, 0, &accepted) == PLAINROOT_UI_RESULT_OK && accepted)
            ++static_cast<Workbench*>(data)->tree_loads;
        }, this));
    const auto folder = tree_row(1, 0, "src");
    tree = files.get();
    if (!tree || plainroot_ui_tree_apply_nodes_v1(tree, &folder, 1) != PLAINROOT_UI_RESULT_OK ||
        !add_tab(group.get(), "Files", files.release())) return false;
    if (plainroot_ui_widget_add_child_v1(slot, group.get()) != PLAINROOT_UI_RESULT_OK) return false;
    tabs = std::move(group);
    return true;
  }

  bool key(std::uint32_t key) const {
    for (const std::uint32_t type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
      const plainroot_ui_event_v1 event{sizeof(event), type, key, 0, 0, 0};
      if (plainroot_ui_context_handle_event_v1(context.get(), &event) != PLAINROOT_UI_RESULT_OK)
        return false;
    }
    return true;
  }

  bool on_tab(std::uint32_t index) const {
    std::uint32_t active = 0;
    return plainroot_ui_tabs_get_active_v1(tabs.get(), &active) == PLAINROOT_UI_RESULT_OK && active == index;
  }

  bool render(bool canvas_visible) const {
    const auto before = canvas_frames;
    plainroot::render::CommandListV2 commands;
    if (!commands.valid()) return false;
    const auto result = plainroot_ui_context_emit_v1(context.get(), commands.native_handle());
    if (result != PLAINROOT_UI_RESULT_OK)
      std::cerr << "UI emission returned " << result << '\n';
    return result == PLAINROOT_UI_RESULT_OK &&
        canvas_frames == before + (canvas_visible ? 1u : 0u);
  }

  bool exercise() const {
    constexpr std::string_view draft = "int main() {}";
    if (!check(fixture::layout(context.get(), 390, 844) && on_tab(0), "Lay out the Editor tab") ||
        !check(focus(tabs.get()), "Focus the tab strip") ||
        !check(key(PLAINROOT_UI_KEY_TAB) && focused(editor), "Move focus from the strip to the editor") ||
        !check(plainroot_ui_context_insert_text_v1(context.get(), draft.data(), text_length(draft)) ==
              PLAINROOT_UI_RESULT_OK, "Enter the editor draft") ||
        !check(fixture::layout(context.get(), 390, 844) && render(false),
            "Render the Editor tab without invoking Canvas"))
      return false;

    if (!check(focus(tabs.get()) && key(PLAINROOT_UI_KEY_RIGHT) && on_tab(1) &&
          fixture::layout(context.get(), 768, 1024) && fixture::named(root, markdown_heading) &&
          render(false), "Reach and render the Markdown tab after resizing"))
      return false;

    const auto actions = canvas_actions;
    if (!check(key(PLAINROOT_UI_KEY_RIGHT) && on_tab(2) && fixture::layout(context.get(), 1366, 768),
            "Reach the Canvas tab after resizing") ||
        !check(key(PLAINROOT_UI_KEY_TAB) && focused(canvas) && key(PLAINROOT_UI_KEY_ENTER) &&
            canvas_actions == actions + 1, "Dispatch the Canvas keyboard action") ||
        !check(fixture::layout(context.get(), 1366, 768) && render(true),
            "Render the active Canvas drawing"))
      return false;

    const auto loads = tree_loads;
    if (!check(focus(tabs.get()) && key(PLAINROOT_UI_KEY_RIGHT) && on_tab(3) &&
        fixture::layout(context.get(), 768, 1024) && !fixture::named(tree, "main.cpp") &&
        fixture::activate(tree, "src", PLAINROOT_UI_ACCESSIBILITY_ACTION_EXPAND, PLAINROOT_UI_WIDGET_TREE_ITEM) &&
        fixture::layout(context.get(), 768, 1024) && fixture::named(tree, "main.cpp") &&
        tree_loads == loads + 1 && render(false), "Mount and expand the host's native workspace tree")) return false;

    const char* selection = nullptr;
    std::uint32_t length = 0;
    return check(focus(tabs.get()) && key(PLAINROOT_UI_KEY_RIGHT) && on_tab(0) &&
        fixture::layout(context.get(), 1366, 768) && key(PLAINROOT_UI_KEY_TAB) && focused(editor) &&
        plainroot_ui_text_area_set_selection_v1(editor, 0, draft.size()) == PLAINROOT_UI_RESULT_OK &&
        plainroot_ui_context_get_selection_v1(context.get(), &selection, &length) == PLAINROOT_UI_RESULT_OK &&
        selection && std::string_view(selection, length) == draft &&
        fixture::layout(context.get(), 1366, 768) && render(false),
        "Return to the Editor tab and recover focus and the draft");
  }

  bool detach() {
    const auto detached = plainroot_ui_widget_remove_child_v1(slot, tabs.get());
    tabs.reset();
    slot = editor = canvas = tree = nullptr;
    const auto actions = canvas_actions;
    const auto workspace = workspace_actions;
    return check(detached == PLAINROOT_UI_RESULT_OK && fixture::layout(context.get(), 1366, 768) &&
        !fixture::named(root, tabs_name) &&
        fixture::activate(root, "Configure", PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) &&
        key(PLAINROOT_UI_KEY_ENTER) && workspace_actions == workspace + 1 && canvas_actions == actions &&
        fixture::layout(context.get(), 1366, 768) && render(false),
        "Detach the native tabs while keeping shell input and rendering available");
  }

  bool cycle(plainroot_ui_widget* next_slot) {
    if (!check(mount(next_slot), "Mount the native document tabs")) return false;
    const bool exercised = exercise();
    return detach() && exercised;
  }
};

bool test_cpp() {
  Workbench fixture;
  if (!fixture.initialize()) return false;
  generated::Host host{};
  host.data = &fixture;
  host.action = [](void* data, std::string_view command) {
    static_cast<Workbench*>(data)->action(command);
  };
  host.slot = [](void* data, std::string_view id, plainroot_ui_widget* slot) {
    if (id == slot_id) static_cast<Workbench*>(data)->slot = slot;
  };
  for (int generation = 0; generation != 2; ++generation) {
    auto view = own_widget(generated::create_workspace(fixture.context.get(), host));
    if (!check(view && plainroot_ui_widget_add_child_v1(fixture.root, view.get()) ==
          PLAINROOT_UI_RESULT_OK, "Mount the C++ application view") ||
        !fixture.cycle(fixture.slot)) return false;
  }
  return true;
}

#ifdef TEST_LUA_EXPORT
bool test_lua(const char* path) {
  Workbench fixture;
  if (!fixture.initialize()) return false;
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  std::vector<plainroot_toolkit_lua_route_definition_v1> routes;
  for (const auto& entry : generated::views)
    if (!entry.dialog) routes.push_back({sizeof(routes.front()), entry.id.data(), text_length(entry.id)});
  options.route_definitions = routes.data();
  options.route_definition_count = routes.size();
  options.user_data = &fixture;
  options.action = [](void* data, const char* command, std::uint32_t size) {
    static_cast<Workbench*>(data)->action({command, size});
  };
  std::array<char, 512> error{};
  plainroot_toolkit_lua_view* raw = nullptr;
  if (!check(plainroot_toolkit_lua_view_create_v1(fixture.context.get(), fixture.root, path, &options,
        &raw, error.data(), error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK, error.data())) return false;
  const auto destroy = [](plainroot_toolkit_lua_view* view) {
    (void)plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0);
  };
  const std::unique_ptr<plainroot_toolkit_lua_view, decltype(destroy)> view(raw, destroy);
  const auto attach_and_exercise = [&] {
    return fixture.cycle(plainroot_toolkit_lua_view_get_slot_v1(
        view.get(), slot_id.data(), text_length(slot_id)));
  };
  return attach_and_exercise() &&
      check(plainroot_toolkit_lua_view_reload_v1(view.get(), error.data(), error.size()) ==
          PLAINROOT_TOOLKIT_LUA_RESULT_OK, error.data()) && attach_and_exercise();
}
#endif

}  // namespace

int main(int argc, char** argv) {
  if (!check(test_cpp(), "C++ document slot lifecycle failed")) return 1;
#ifdef TEST_LUA_EXPORT
  if (argc != 2 || !check(test_lua(argv[1]), "Lua document slot lifecycle failed")) return 1;
#else
  (void)argc;
  (void)argv;
  std::cout << "Lua document slot lifecycle skipped because Toolkit Lua is unavailable\n";
#endif
}
