#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"

#include <cairo.h>
#include <plainroot/render/canvas.hpp>
#include <plainroot/ui/accessibility.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>
#include <ranges>
#include <span>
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

struct TextBlock {
  Rect bounds;
  Rect clip;
  std::string_view text;
  std::uint32_t role;
};

struct Label {
  Rect bounds;
  Rect limits;
  std::string text;
  float font_size;
};

struct Drawing {
  std::vector<Box> boxes;
  std::vector<Gap> gaps;
  std::vector<std::pair<Rect, float>> marks;
  std::vector<Label> labels;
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

bool has_caption(std::uint32_t role, const DesignWidget* owner) {
  switch (role) {
    case PLAINROOT_UI_WIDGET_BUTTON:
      return owner && (owner->kind == Kind::button || owner->kind == Kind::extended_fab);
    case PLAINROOT_UI_WIDGET_LINK:
    case PLAINROOT_UI_WIDGET_SWITCH:
    case PLAINROOT_UI_WIDGET_CHECKBOX:
    case PLAINROOT_UI_WIDGET_RADIO_BUTTON:
    case PLAINROOT_UI_WIDGET_CHIP:
    case PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION:
    case PLAINROOT_UI_WIDGET_LIST_BOX_OPTION:
    case PLAINROOT_UI_WIDGET_NAVIGATION_DRAWER_ITEM:
    case PLAINROOT_UI_WIDGET_SPLIT_BUTTON:
      return true;
    default:
      return false;
  }
}

void collect_boxes(const plainroot_ui_widget* widget, const plainroot_ui_rect_v1& page, Rect clip,
    const std::unordered_map<const plainroot_ui_widget*, const DesignWidget*>& authored,
    std::vector<Box>& boxes, std::vector<TextBlock>* text_blocks, const DesignWidget* owner = nullptr) {
  const auto bounds = bounds_of(widget, page);
  const auto visible = intersect(clip, bounds);
  if (!has_area(visible)) return;
  if (auto found = authored.find(widget); found != authored.end()) {
    owner = found->second;
    boxes.push_back({owner, bounds, clip});
  }

  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(widget, &info) != PLAINROOT_UI_RESULT_OK) return;
  if (text_blocks) {
    plainroot_ui_accessible_details_v1 details{};
    details.struct_size = sizeof(details);
    if (info.name_length && has_caption(info.role, owner)) {
      text_blocks->push_back({bounds, visible, {info.name_utf8, info.name_length}, info.role});
    } else if (plainroot_ui_widget_accessible_details_v1(widget, &details) == PLAINROOT_UI_RESULT_OK &&
        details.has_text && details.text_length) {
      text_blocks->push_back({bounds, visible, {details.text_utf8, details.text_length}, info.role});
    }
  }
  std::size_t count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(widget, &count) != PLAINROOT_UI_RESULT_OK) return;
  std::uint32_t active = 0;
  if (info.role == PLAINROOT_UI_WIDGET_TABS &&
      plainroot_ui_tabs_get_active_v1(widget, &active) == PLAINROOT_UI_RESULT_OK) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(widget, active, &child) == PLAINROOT_UI_RESULT_OK)
      collect_boxes(child, page, clip, authored, boxes, text_blocks, owner);
    return;
  }
  if (info.role == PLAINROOT_UI_WIDGET_SCROLL_AREA || info.role == PLAINROOT_UI_WIDGET_VIEW_SWITCHER ||
      info.role == PLAINROOT_UI_WIDGET_CAROUSEL) clip = visible;
  for (std::size_t index = 0; index < count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(widget, index, &child) == PLAINROOT_UI_RESULT_OK)
      collect_boxes(child, page, clip, authored, boxes, text_blocks, owner);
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

std::vector<Box> blueprint_boxes(const plainroot_ui_widget* root, const std::vector<DesignWidget>& items,
    std::vector<TextBlock>* text_blocks = nullptr) {
  const auto page = widget_bounds(root);
  const Rect viewport{0, 0, page.width, page.height};
  std::vector<Box> boxes;
  if (!has_area(viewport)) return boxes;
  std::unordered_map<const plainroot_ui_widget*, const DesignWidget*> authored;
  authored.reserve(items.size());
  for (const auto& item : items) authored.emplace(item.widget, &item);
  collect_boxes(root, page, viewport, authored, boxes, text_blocks);
  return boxes;
}

void add_text_marks(Drawing& drawing, const TextBlock& block, const plainroot_render_text_context* font, bool rtl) {
  const bool multiline = block.role == PLAINROOT_UI_WIDGET_RICH_TEXT || block.role == PLAINROOT_UI_WIDGET_TEXT_AREA;
  const bool input = block.role == PLAINROOT_UI_WIDGET_TEXT_FIELD || block.role == PLAINROOT_UI_WIDGET_TEXT_AREA;
  const bool centered = block.role == PLAINROOT_UI_WIDGET_BUTTON || block.role == PLAINROOT_UI_WIDGET_SPLIT_BUTTON ||
      block.role == PLAINROOT_UI_WIDGET_BUTTON_GROUP_OPTION;
  double start = input ? 12 : 3;
  if (block.role == PLAINROOT_UI_WIDGET_SWITCH) start = 64;
  if (block.role == PLAINROOT_UI_WIDGET_RADIO_BUTTON || block.role == PLAINROOT_UI_WIDGET_CHECKBOX) start = 32;
  const double end = input ? 12 : 3;
  const auto width = block.bounds.width - start - end;
  if (width <= 0) return;
  const auto size = static_cast<float>(block.role == PLAINROOT_UI_WIDGET_LABEL
      ? std::clamp(block.bounds.height * 0.7, 8.0, 56.0) : 14);
  const auto direction = rtl ? PLAINROOT_RENDER_TEXT_PARAGRAPH_DIRECTION_RTL : PLAINROOT_RENDER_TEXT_PARAGRAPH_DIRECTION_LTR;
  const plainroot_render_text_paragraph_options_v1 options{
      sizeof(options), multiline ? static_cast<float>(width) : 0.0F, size, 0, direction, 0,
      plainroot_i18n_language_tag_v1()};
  const plainroot_render_text_run_v1 run{sizeof(run), block.text.data(), text_length(block.text)};
  std::unique_ptr<plainroot_render_text_paragraph_layout, decltype(&plainroot_render_text_paragraph_layout_destroy)>
      paragraph(plainroot_render_text_paragraph_layout_create_v1(font, &options, &run, 1),
          plainroot_render_text_paragraph_layout_destroy);
  plainroot_render_text_paragraph_metrics_v1 metrics{};
  metrics.struct_size = sizeof(metrics);
  if (!paragraph || !plainroot_render_text_paragraph_layout_metrics_v1(paragraph.get(), &metrics)) return;
  double top = block.bounds.y + (multiline ? (input ? 6 : 0) : (block.bounds.height - metrics.height) / 2);
  const double thickness = std::clamp(size * 0.20, 2.0, 6.0);
  for (std::size_t index = 0; index < metrics.line_count && top < block.clip.y + block.clip.height; ++index) {
    plainroot_render_text_paragraph_line_v1 line{};
    line.struct_size = sizeof(line);
    if (!plainroot_render_text_paragraph_layout_line_v1(paragraph.get(), index, &line)) break;
    const auto length = std::min(width, static_cast<double>(line.width));
    const auto remaining = width - length;
    const auto offset = centered ? remaining / 2 : rtl ? remaining : 0;
    const auto x = block.bounds.x + (rtl ? end : start) + offset;
    const auto mark = intersect({x, top + std::max(0.0, (line.height - thickness) / 2), length, thickness}, block.clip);
    if (has_area(mark)) drawing.marks.emplace_back(mark, 0.54F);
    top += line.height;
  }
}

void add_size_labels(Drawing& drawing, const plainroot_render_text_context* font, bool rtl,
    std::span<const std::pair<Rect, float>> text_marks) {
  // Place leaf measurements first so a containing box can use another corner.
  for (const auto& box : drawing.boxes | std::views::reverse) {
    const Rect interior = intersect({box.bounds.x + 1, box.bounds.y + 1,
        box.bounds.width - 2, box.bounds.height - 2}, box.clip);
    constexpr float preferred_font_size = 10;
    constexpr float minimum_font_size = 8;
    constexpr double vertical_padding = 3;
    constexpr double horizontal_padding = 8;
    if (interior.height < minimum_font_size + vertical_padding || interior.width <= horizontal_padding) continue;
    auto text = widget_size_pixels(box.bounds.width, box.bounds.height);
    if (text.empty()) continue;
    const plainroot_render_text_layout_options_v1 options{
        sizeof(options), text.data(), text_length(text), preferred_font_size, PLAINROOT_RENDER_TEXT_LTR, 0, nullptr};
    std::unique_ptr<plainroot_render_text_layout, decltype(&plainroot_render_text_layout_destroy)> layout(
        plainroot_render_text_layout_create_v1(font, &options), plainroot_render_text_layout_destroy);
    plainroot_render_text_metrics_v1 metrics{};
    metrics.struct_size = sizeof(metrics);
    if (!layout || !plainroot_render_text_layout_metrics_v1(layout.get(), &metrics) || metrics.advance_x <= 0) continue;
    const auto width_scale = (interior.width - horizontal_padding) / std::ceil(metrics.advance_x);
    const auto scale = std::min({1.0, (interior.height - vertical_padding) / preferred_font_size, width_scale});
    const auto font_size = static_cast<float>(preferred_font_size * scale);
    if (font_size < minimum_font_size) continue;
    const auto width = std::ceil(metrics.advance_x) * scale + horizontal_padding;
    const auto height = font_size + vertical_padding;
    const double right = interior.x + interior.width - width;
    std::optional<Rect> position;
    double least_overlap = std::numeric_limits<double>::infinity();
    for (const auto y : {interior.y, interior.y + interior.height - height}) {
      for (const auto x : {rtl ? interior.x : right, rtl ? right : interior.x}) {
        const Rect candidate{x, y, width, height};
        if (std::ranges::any_of(drawing.labels, [candidate](const Label& label) {
              return has_area(intersect(candidate, label.bounds));
            })) continue;
        double overlap = 0;
        for (const auto& mark : text_marks) {
          const auto covered = intersect(candidate, mark.first);
          overlap += covered.width * covered.height;
        }
        if (overlap < least_overlap) {
          position = candidate;
          least_overlap = overlap;
        }
        if (least_overlap == 0) break;
      }
      if (least_overlap == 0) break;
    }
    if (position) drawing.labels.push_back({*position, interior, std::move(text), font_size});
  }
}

Drawing make_drawing(const plainroot_ui_widget* root, const std::vector<DesignWidget>& items, NodeId selection,
    const plainroot_render_text_context* font, bool rtl) {
  const auto page = widget_bounds(root);
  const Rect viewport{0, 0, page.width, page.height};
  Drawing drawing;
  if (!has_area(viewport)) return drawing;
  std::vector<TextBlock> text_blocks;
  drawing.boxes = blueprint_boxes(root, items, &text_blocks);
  drawing.marks.emplace_back(viewport, 1.0F);
  add_frame(drawing, viewport, viewport, 1, 0.55F);
  for (const auto& box : drawing.boxes) {
    const bool container = is_layout(box.widget->kind);
    if (!container) drawing.marks.emplace_back(intersect(box.bounds, box.clip), 0.96F);
    add_frame(drawing, box.bounds, box.clip, 1, container ? 0.65F : 0.30F);
  }
  const auto text_start = drawing.marks.size();
  for (const auto& block : text_blocks) add_text_marks(drawing, block, font, rtl);
  const auto text_count = drawing.marks.size() - text_start;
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
    drawing.labels.push_back({label, gap.clip, std::move(text), 11});
  }
  add_size_labels(drawing, font, rtl, std::span(drawing.marks).subspan(text_start, text_count));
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
  for (const auto& label : drawing.labels) {
    const auto& rect = label.bounds;
    cairo_save(cr);
    cairo_rectangle(cr, rect.x, rect.y, rect.width, rect.height);
    cairo_clip(cr);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_paint(cr);
    cairo_set_source_rgb(cr, 0.13, 0.13, 0.13);
    cairo_set_font_size(cr, label.font_size);
    cairo_text_extents_t extents{};
    cairo_text_extents(cr, label.text.c_str(), &extents);
    const double text_width = std::max(extents.x_advance, extents.x_bearing + extents.width);
    cairo_translate(cr, rect.x + 4, rect.y + label.font_size + 1);
    if (text_width > rect.width - 8) cairo_scale(cr, (rect.width - 8) / text_width, 1);
    cairo_move_to(cr, 0, 0);
    cairo_show_text(cr, label.text.c_str());
    cairo_restore(cr);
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
  const auto drawing = make_drawing(self.preview_page_, self.preview_.items(), self.selection_,
      self.measurement_font_.get(), self.text_direction_ == PLAINROOT_UI_TEXT_RTL);
  plainroot::render::Canvas2D canvas(commands, {bounds->x, bounds->y, bounds->width, bounds->height});
  const auto projected = [&](Rect rect) {
    return Rect{visual.x + rect.x * scale, visual.y + rect.y * scale, rect.width * scale, rect.height * scale};
  };
  const auto fill = [&](Rect rect, float gray) {
    return !has_area(rect) || canvas.fill_rect(projected(rect), {gray, gray, gray, 1});
  };
  for (const auto& [rect, gray] : drawing.marks)
    if (!fill(rect, gray)) return 0;
  std::vector<Rect> placed_labels;
  for (const auto& [rect, limits, text, font_size] : drawing.labels) {
    auto label = projected(rect);
    auto text_scale = scale;
    if (scale < 1) {
      // Keep annotations legible in Fit when their allotted space permits it.
      const auto area = projected(limits);
      text_scale = static_cast<float>(std::clamp(std::min(area.width / rect.width, area.height / rect.height),
                                                static_cast<double>(scale), 1.0));
      const auto width = std::min(rect.width * text_scale, area.width);
      const auto height = std::min(rect.height * text_scale, area.height);
      label = {std::clamp(label.x + (label.width - width) / 2, area.x, area.x + std::max(0.0, area.width - width)),
               std::clamp(label.y + (label.height - height) / 2, area.y, area.y + std::max(0.0, area.height - height)),
               width, height};
      if (std::ranges::any_of(placed_labels, [label](Rect other) { return has_area(intersect(label, other)); }))
        continue;
      placed_labels.push_back(label);
    }
    const plainroot_render_text_layout_options_v1 options{
        sizeof(options), text.data(), text_length(text), font_size * text_scale, PLAINROOT_RENDER_TEXT_LTR, 0, "en"};
    std::unique_ptr<plainroot_render_text_layout, decltype(&plainroot_render_text_layout_destroy)> layout(
        plainroot_render_text_layout_create_v1(self.measurement_font_.get(), &options),
        plainroot_render_text_layout_destroy);
    if (!layout || !canvas.fill_rect(label, {1, 1, 1, 1}) || !canvas.draw_text_layout(layout.get(),
        {label.x + 4 * text_scale, label.y + (font_size + 1) * text_scale}, {0.13F, 0.13F, 0.13F, 1})) return 0;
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
  pending_blueprint_png_ = encode_png(make_drawing(preview_page_, preview_.items(), 0,
      measurement_font_.get(), text_direction_ == PLAINROOT_UI_TEXT_RTL), width, height);
  if (pending_blueprint_png_.empty()) {
    status(_("Could not export the Blueprint image."));
    return;
  }
  choose(Chooser::blueprint_png);
  if (chooser_ == Chooser::none) pending_blueprint_png_.clear();
}

}  // namespace plainroot::designer
