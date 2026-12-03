#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <cairo.h>
#include <plainroot/render/canvas.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <unordered_map>

namespace plainroot::designer {
namespace {

using plainroot::render::Rect;

struct Box {
  const DesignWidget* widget;
  Rect bounds;
  Rect clip;
};

struct Gap {
  Rect line;
  double length;
  bool horizontal;
  Rect clip;
};

struct Drawing {
  std::vector<Box> boxes;
  std::vector<Gap> gaps;
  std::vector<std::pair<Rect, float>> marks;
  std::vector<std::pair<Rect, std::string>> labels;
};

plainroot_ui_rect_v1 widget_bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  (void)plainroot_ui_widget_bounds_v1(widget, &bounds);
  return bounds;
}

Rect bounds_of(const plainroot_ui_widget* widget, const plainroot_ui_rect_v1& page) {
  const auto bounds = widget_bounds(widget);
  return {bounds.x - page.x, bounds.y - page.y, bounds.width, bounds.height};
}

Rect intersect(Rect lhs, Rect rhs) {
  const auto x = std::max(lhs.x, rhs.x);
  const auto y = std::max(lhs.y, rhs.y);
  return {x, y, std::max(0.0, std::min(lhs.x + lhs.width, rhs.x + rhs.width) - x),
          std::max(0.0, std::min(lhs.y + lhs.height, rhs.y + rhs.height) - y)};
}

bool has_area(Rect rect) {
  return rect.width > 0 && rect.height > 0;
}

void collect_boxes(const plainroot_ui_widget* widget, const plainroot_ui_rect_v1& page, Rect clip,
    const std::unordered_map<const plainroot_ui_widget*, const DesignWidget*>& authored, std::vector<Box>& boxes) {
  const auto bounds = bounds_of(widget, page);
  const auto visible = intersect(clip, bounds);
  if (!has_area(visible)) return;
  if (auto found = authored.find(widget); found != authored.end()) boxes.push_back({found->second, bounds, clip});

  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(widget, &info) != PLAINROOT_UI_RESULT_OK) return;
  std::size_t count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(widget, &count) != PLAINROOT_UI_RESULT_OK) return;
  std::uint32_t active = 0;
  if (info.role == PLAINROOT_UI_WIDGET_TABS &&
      plainroot_ui_tabs_get_active_v1(widget, &active) == PLAINROOT_UI_RESULT_OK) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(widget, active, &child) == PLAINROOT_UI_RESULT_OK)
      collect_boxes(child, page, clip, authored, boxes);
    return;
  }
  if (info.role == PLAINROOT_UI_WIDGET_SCROLL_AREA || info.role == PLAINROOT_UI_WIDGET_VIEW_SWITCHER ||
      info.role == PLAINROOT_UI_WIDGET_CAROUSEL) clip = visible;
  for (std::size_t index = 0; index < count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(widget, index, &child) == PLAINROOT_UI_RESULT_OK)
      collect_boxes(child, page, clip, authored, boxes);
  }
}

void collect_gaps(Drawing& drawing) {
  // Measure the nearest sibling on each axis, in actual layout order. This
  // also covers mirrored rows and the columns and rows of wrapping layouts.
  for (const auto& box : drawing.boxes) {
    for (const bool horizontal : {true, false}) {
      std::optional<Gap> nearest;
      for (const auto& other : drawing.boxes) {
        if (box.widget == other.widget || box.widget->parent != other.widget->parent) continue;
        const auto a = box.bounds;
        const auto b = other.bounds;
        const auto start = horizontal ? a.x + a.width : a.y + a.height;
        const auto end = horizontal ? b.x : b.y;
        const auto length = end - start;
        if (length < 0 || (nearest && length >= nearest->length)) continue;
        const auto overlap_start = horizontal ? std::max(a.y, b.y) : std::max(a.x, b.x);
        const auto overlap_end = horizontal ? std::min(a.y + a.height, b.y + b.height)
                                            : std::min(a.x + a.width, b.x + b.width);
        if (overlap_end <= overlap_start) continue;
        const auto middle = (overlap_start + overlap_end) / 2.0F;
        const Rect line = horizontal ? Rect{start, middle, length, 1} : Rect{middle, start, 1, length};
        const auto clip = intersect(box.clip, other.clip);
        const auto clipped = intersect(line, clip);
        if (clipped.width + 0.01 < line.width || clipped.height + 0.01 < line.height) continue;
        nearest = Gap{line, length, horizontal, clip};
      }
      if (nearest && nearest->length >= 0.1) drawing.gaps.push_back(*nearest);
    }
  }
}

std::string pixels(double distance) {
  std::array<char, 64> text{};
  if (std::abs(distance - std::round(distance)) < 0.05F)
    std::snprintf(text.data(), text.size(), _("%.0f px"), distance);
  else
    std::snprintf(text.data(), text.size(), _("%.1f px"), distance);
  return text.data();
}

void add_frame(Drawing& drawing, Rect rect, Rect clip, float thickness, float gray) {
  for (const auto edge : {Rect{rect.x, rect.y, rect.width, thickness},
                         Rect{rect.x, rect.y + rect.height - thickness, rect.width, thickness},
                         Rect{rect.x, rect.y, thickness, rect.height},
                         Rect{rect.x + rect.width - thickness, rect.y, thickness, rect.height}}) {
    const auto mark = intersect(edge, clip);
    if (has_area(mark)) drawing.marks.emplace_back(mark, gray);
  }
}

std::vector<Box> blueprint_boxes(const plainroot_ui_widget* root, const std::vector<DesignWidget>& items) {
  const auto page = widget_bounds(root);
  const Rect viewport{0, 0, page.width, page.height};
  std::vector<Box> boxes;
  if (!has_area(viewport)) return boxes;
  std::unordered_map<const plainroot_ui_widget*, const DesignWidget*> authored;
  authored.reserve(items.size());
  for (const auto& item : items) authored.emplace(item.widget, &item);
  collect_boxes(root, page, viewport, authored, boxes);
  return boxes;
}

Drawing make_drawing(const plainroot_ui_widget* root, const std::vector<DesignWidget>& items, NodeId selection) {
  const auto page = widget_bounds(root);
  const Rect viewport{0, 0, page.width, page.height};
  Drawing drawing;
  if (!has_area(viewport)) return drawing;
  drawing.boxes = blueprint_boxes(root, items);
  drawing.marks.emplace_back(viewport, 1.0F);
  add_frame(drawing, viewport, viewport, 1, 0.55F);
  for (const auto& box : drawing.boxes) {
    const bool container = is_layout(box.widget->kind);
    if (!container) drawing.marks.emplace_back(intersect(box.bounds, box.clip), 0.96F);
    add_frame(drawing, box.bounds, box.clip, 1, container ? 0.65F : 0.30F);
  }
  if (const auto selected = std::ranges::find_if(drawing.boxes, [selection](const Box& box) {
        return box.widget->id == selection;
      }); selected != drawing.boxes.end()) add_frame(drawing, selected->bounds, selected->clip, 2, 0.16F);

  collect_gaps(drawing);
  for (const auto& gap : drawing.gaps) {
    const auto line = gap.line;
    drawing.marks.emplace_back(line, 0.32F);
    const Rect first = gap.horizontal ? Rect{line.x, line.y - 3, 1, 7} : Rect{line.x - 3, line.y, 7, 1};
    const Rect last = gap.horizontal ? Rect{line.x + line.width - 1, line.y - 3, 1, 7}
                                     : Rect{line.x - 3, line.y + line.height - 1, 7, 1};
    drawing.marks.emplace_back(intersect(first, gap.clip), 0.32F);
    drawing.marks.emplace_back(intersect(last, gap.clip), 0.32F);

    auto text = pixels(gap.length);
    const auto width = 8.0 + 6.5 * static_cast<double>(text.size());
    constexpr double height = 16;
    if (width > gap.clip.width || height > gap.clip.height) continue;
    const Rect label{
        std::clamp(gap.horizontal ? line.x + (line.width - width) / 2.0F : line.x + 5,
                   gap.clip.x, gap.clip.x + gap.clip.width - width),
        std::clamp(gap.horizontal ? line.y - height - 3 : line.y + (line.height - height) / 2.0F,
                   gap.clip.y, gap.clip.y + gap.clip.height - height),
        width, height};
    drawing.labels.emplace_back(label, std::move(text));
  }
  return drawing;
}

std::vector<std::byte> encode_png(const Drawing& drawing, unsigned width, unsigned height) {
  using Surface = std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)>;
  using Context = std::unique_ptr<cairo_t, decltype(&cairo_destroy)>;
  Surface surface(cairo_image_surface_create(CAIRO_FORMAT_RGB24, width, height), cairo_surface_destroy);
  Context context(cairo_create(surface.get()), cairo_destroy);
  if (cairo_status(context.get()) != CAIRO_STATUS_SUCCESS) return {};
  auto* cr = context.get();
  for (const auto& [rect, gray] : drawing.marks) {
    cairo_set_source_rgb(cr, gray, gray, gray);
    cairo_rectangle(cr, rect.x, rect.y, rect.width, rect.height);
    cairo_fill(cr);
  }
  cairo_select_font_face(cr, "sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
  cairo_set_font_size(cr, 11);
  for (const auto& [rect, text] : drawing.labels) {
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_rectangle(cr, rect.x, rect.y, rect.width, rect.height);
    cairo_fill(cr);
    cairo_set_source_rgb(cr, 0.13, 0.13, 0.13);
    cairo_move_to(cr, rect.x + 4, rect.y + 12);
    cairo_show_text(cr, text.c_str());
  }
  if (cairo_status(cr) != CAIRO_STATUS_SUCCESS) return {};

  std::vector<std::byte> png;
  const auto append = [](void* data, const unsigned char* bytes, unsigned count) -> cairo_status_t {
    try {
      auto& output = *static_cast<std::vector<std::byte>*>(data);
      const auto* first = reinterpret_cast<const std::byte*>(bytes);
      output.insert(output.end(), first, first + count);
      return CAIRO_STATUS_SUCCESS;
    } catch (...) {
      return CAIRO_STATUS_NO_MEMORY;
    }
  };
  if (cairo_surface_write_to_png_stream(surface.get(), append, &png) != CAIRO_STATUS_SUCCESS) return {};
  return png;
}

}  // namespace

std::vector<NodeId> DesignerUi::blueprint_widgets_at(float x, float y) const {
  const auto page = widget_bounds(preview_page_);
  plainroot_ui_rect_v1 visual{};
  visual.struct_size = sizeof(visual);
  if (page.width <= 0 || plainroot_ui_widget_visual_bounds_v1(preview_page_, &visual) != PLAINROOT_UI_RESULT_OK ||
      visual.width <= 0) return {};
  const auto scale = visual.width / page.width;
  const auto px = (x - visual.x) / scale;
  const auto py = (y - visual.y) / scale;
  std::vector<NodeId> ids;
  for (const auto& box : blueprint_boxes(preview_page_, preview_.items())) {
    const auto rect = intersect(box.bounds, box.clip);
    if (px >= rect.x && px < rect.x + rect.width && py >= rect.y && py < rect.y + rect.height)
      ids.push_back(box.widget->id);
  }
  return ids;
}

int DesignerUi::render_blueprint(void* data, const plainroot_ui_rect_v1* bounds,
    const plainroot_ui_theme_v1*, plainroot_render_command_list_v2* commands) {
  auto& self = *static_cast<DesignerUi*>(data);
  const auto page = widget_bounds(self.preview_page_);
  plainroot_ui_rect_v1 visual{};
  visual.struct_size = sizeof(visual);
  if (page.width <= 0 || page.height <= 0 ||
      plainroot_ui_widget_visual_bounds_v1(self.preview_page_, &visual) != PLAINROOT_UI_RESULT_OK ||
      visual.width <= 0) return 1;
  const float scale = visual.width / page.width;
  const auto drawing = make_drawing(self.preview_page_, self.preview_.items(), self.selection_);
  plainroot::render::Canvas2D canvas(commands, {bounds->x, bounds->y, bounds->width, bounds->height});
  const auto projected = [&](Rect rect) {
    return Rect{visual.x + rect.x * scale, visual.y + rect.y * scale, rect.width * scale, rect.height * scale};
  };
  const auto fill = [&](Rect rect, float gray) {
    return !has_area(rect) || canvas.fill_rect(projected(rect), {gray, gray, gray, 1});
  };
  for (const auto& [rect, gray] : drawing.marks)
    if (!fill(rect, gray)) return 0;
  const float text_scale = std::max(1.0F, scale);
  std::vector<Rect> placed_labels;
  for (const auto& [rect, text] : drawing.labels) {
    auto label = projected(rect);
    if (scale < 1) {
      // The ruler follows zoom, but its caption remains readable in Fit.
      if (rect.width > visual.width || rect.height > visual.height) continue;
      label.x = std::clamp(label.x + (label.width - rect.width) / 2.0, static_cast<double>(visual.x),
                          visual.x + visual.width - rect.width);
      label.y = std::clamp(label.y + (label.height - rect.height) / 2.0, static_cast<double>(visual.y),
                          visual.y + visual.height - rect.height);
      label.width = rect.width;
      label.height = rect.height;
      if (std::ranges::any_of(placed_labels, [label](Rect other) { return has_area(intersect(label, other)); }))
        continue;
      placed_labels.push_back(label);
    }
    const plainroot_render_text_layout_options_v1 options{
        sizeof(options), text.data(), text_length(text), 11 * text_scale, PLAINROOT_RENDER_TEXT_LTR, 0, "en"};
    std::unique_ptr<plainroot_render_text_layout, decltype(&plainroot_render_text_layout_destroy)> layout(
        plainroot_render_text_layout_create_v1(self.measurement_font_.get(), &options),
        plainroot_render_text_layout_destroy);
    if (!layout || !canvas.fill_rect(label, {1, 1, 1, 1}) || !canvas.draw_text_layout(layout.get(),
        {label.x + 4 * text_scale, label.y + 12 * text_scale}, {0.13F, 0.13F, 0.13F, 1})) return 0;
  }
  return canvas.finish();
}

void DesignerUi::export_blueprint() {
  if (!preview_visible() || sheet_ == Sheet::proposal || chooser_ != Chooser::none || !window_) return;
  const auto [width, height] = viewport_size();
  const auto page = widget_bounds(preview_page_);
  if (std::abs(page.width - static_cast<float>(width)) > 0.5F ||
      std::abs(page.height - static_cast<float>(height)) > 0.5F) {
    status(_("Could not export the Blueprint image."));
    return;
  }
  pending_blueprint_png_ = encode_png(make_drawing(preview_page_, preview_.items(), 0), width, height);
  if (pending_blueprint_png_.empty()) {
    status(_("Could not export the Blueprint image."));
    return;
  }
  choose(Chooser::blueprint_png);
  if (chooser_ == Chooser::none) pending_blueprint_png_.clear();
}

}  // namespace plainroot::designer
