#include "builtin_widgets.hpp"

#include "designer_ui_helpers.hpp"

#include <plainroot/render/canvas.hpp>
#include <plainroot/ui/tree.h>

#include <array>

#ifdef DESIGNER_WITH_MARKDOWN
#include <plainroot/ui/mdviewer.h>
#endif

namespace plainroot::designer {
namespace {

plainroot_ui_tree_node_v1 tree_node(std::uint64_t id, std::uint64_t parent, std::uint64_t order,
                                   std::string_view title, bool directory = false) {
  plainroot_ui_tree_node_v1 node{};
  node.struct_size = sizeof(node);
  node.id = id;
  node.parent_id = parent;
  node.sibling_order = order;
  node.label_utf8 = title.data();
  node.label_length = text_length(title);
  node.icon = directory ? PLAINROOT_UI_ICON_FOLDER : 0;
  node.enabled = node.visible = node.selectable = 1;
  node.can_have_children = directory;
  node.children_state = directory ? PLAINROOT_UI_TREE_CHILDREN_UNLOADED : PLAINROOT_UI_TREE_CHILDREN_LOADED;
  return node;
}

void tree_event(void*, plainroot_ui_widget* tree, const plainroot_ui_tree_event_v1* event) {
  if (event->kind != PLAINROOT_UI_TREE_EVENT_CHILDREN_REQUESTED || event->node_id != 1) return;
  const std::array children{tree_node(3, 1, 0, "main.cpp"), tree_node(4, 1, 1, "view.ui.lua")};
  std::uint8_t accepted = 0;
  (void)plainroot_ui_tree_complete_children_v1(tree, 1, event->request_token, children.data(), children.size(),
      PLAINROOT_UI_TREE_CHILDREN_LOADED, nullptr, 0, &accepted);
}

plainroot_ui_widget* workspace_tree(plainroot_ui_context* context, const Node& node) {
  auto viewport = own_widget(plainroot_ui_vertical_scroll_area_create_v1(context, 0, 144, 0));
  auto tree = own_widget(plainroot_ui_tree_create_v1(
      context, node.label.data(), text_length(node.label), 0, tree_event, nullptr));
  const std::array roots{tree_node(1, 0, 0, "src", true), tree_node(2, 0, 1, "README.md")};
  if (!tree || plainroot_ui_tree_apply_nodes_v1(tree.get(), roots.data(), roots.size()) != PLAINROOT_UI_RESULT_OK ||
      !add_child(viewport.get(), tree.release())) return nullptr;
  return viewport.release();
}

int draw_sample(void*, const plainroot_ui_rect_v1* bounds, const plainroot_ui_theme_v1* theme,
                plainroot_render_command_list_v2* commands) {
  if (bounds->width <= 0 || bounds->height <= 0) return 1;
  const plainroot::render::Rect area{bounds->x, bounds->y, bounds->width, bounds->height};
  const auto& focus = theme->colors[PLAINROOT_UI_COLOR_FOCUS];
  const auto& text = theme->colors[PLAINROOT_UI_COLOR_TEXT_PRIMARY];
  const plainroot::render::Color shape{focus[0], focus[1], focus[2], focus[3]};
  const plainroot::render::Color connector{text[0], text[1], text[2], text[3]};
  const auto x = [&](float fraction) { return area.x + area.width * fraction; };
  const auto y = [&](float fraction) { return area.y + area.height * fraction; };
  plainroot::render::Canvas2D canvas(commands, area);
  return canvas.fill_rect({x(.12F), y(.3F), area.width * .24F, area.height * .4F}, shape) &&
      canvas.fill_rect({x(.36F), y(.5F) - 1, area.width * .28F, 2}, connector) &&
      canvas.fill_rect({x(.64F), y(.3F), area.width * .24F, area.height * .4F}, shape) &&
      canvas.finish();
}

plainroot_ui_widget* canvas_sample(plainroot_ui_context* context, const Node& node) {
  auto canvas = own_widget(plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 0, 0));
  const std::string_view description = _("Sample diagram drawn by Canvas2D.");
  if (!name_widget(canvas.get(), node.label) ||
      plainroot_ui_widget_set_accessibility_role_v1(canvas.get(), PLAINROOT_UI_WIDGET_IMAGE) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_description_v1(canvas.get(), description.data(), text_length(description)) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_minimum_size_v1(canvas.get(), 0, 80) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_render_callback_v1(canvas.get(), draw_sample, nullptr) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return canvas.release();
}

plainroot_ui_widget* editor_sample(plainroot_ui_context* context, const Node& node) {
  auto editor = own_widget(plainroot_ui_text_area_create_v1(context, node.slot_sample.data(),
      text_length(node.slot_sample), "", 0, maximum_value_bytes, 4, 0, nullptr, nullptr));
  return name_widget(editor.get(), node.label) ? editor.release() : nullptr;
}

}  // namespace

const BuiltinWidget& builtin_widget(SlotPreview preview, Kind kind) {
  static const std::array<BuiltinWidget, 5> widgets{{
      {_("Native slot"), _("Reserve space for a widget supplied by the application."),
          "plainroot-ui", "slot"},
      {_("Workspace tree"), _("Preview a folder that expands to reveal sample files."),
          "plainroot-ui", "workspace_tree"},
      {_("Editor pane"), _("Preview a focusable editor area with sample text."),
          "plainroot-editor", "editor"},
      {_("Canvas"), _("Preview a small diagram drawn by Canvas2D."),
          "plainroot-render", "canvas"},
      {_("Markdown"), _("Render a sample of Markdown text."),
          "plainroot-ui-mdviewer", "markdown"},
  }};
  return kind == Kind::markdown ? widgets.back() : widgets[static_cast<std::size_t>(preview)];
}

bool append_builtin_preview(plainroot_ui_context* context, plainroot_ui_widget* parent, const Node& node) {
  if (!add_child(parent, label(context, node.label))) return false;
  if (node.kind == Kind::markdown) {
#ifdef DESIGNER_WITH_MARKDOWN
    if (!node.value.empty()) {
      plainroot_ui_widget* markdown = nullptr;
      if (plainroot_ui_mdviewer_create_v1(context, node.value.data(), text_length(node.value),
            nullptr, &markdown) == PLAINROOT_UI_RESULT_OK)
        return add_child(parent, markdown);
    }
    return add_child(parent, label(context, _("Enter sample Markdown in the inspector.")));
#else
    const auto& descriptor = builtin_widget(SlotPreview::empty, Kind::markdown);
    return add_child(parent, label(context, _("Markdown preview is unavailable."))) &&
        add_child(parent, label(context, descriptor.package, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3));
#endif
  }
  switch (node.slot_preview) {
    case SlotPreview::empty:
      return add_child(parent, label(context, node.value, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3));
    case SlotPreview::workspace_tree:
      return add_child(parent, workspace_tree(context, node));
    case SlotPreview::editor:
      return add_child(parent, editor_sample(context, node));
    case SlotPreview::canvas:
      return add_child(parent, canvas_sample(context, node));
  }
  return false;
}

}  // namespace plainroot::designer
