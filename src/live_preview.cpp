#include "live_preview.hpp"
#include "picker_properties.hpp"
#include "rich_text_properties.hpp"

#include "component_appearance.hpp"
#include "designer_ui_helpers.hpp"
#include "layout_choices.hpp"

#include <plainroot/toolkit/toolkit.h>
#include <plainroot/toolkit/model.h>
#include <plainroot/ui/content.h>

#include <algorithm>
#include <utility>

#ifdef DESIGNER_WITH_MARKDOWN
#include <plainroot/ui/mdviewer.h>
#endif

namespace plainroot::designer {
namespace {

bool set_preview_tooltip(plainroot_ui_widget* widget, const TooltipProperties& tooltip) {
  if (!widget) return false;
  if (tooltip.text.empty()) return true;
  const auto result = tooltip.supporting_text.empty()
      ? plainroot_ui_widget_set_tooltip_v1(widget, tooltip.text.data(), text_length(tooltip.text))
      : plainroot_ui_widget_set_rich_tooltip_v1(widget, tooltip.text.data(), text_length(tooltip.text),
            tooltip.supporting_text.data(), text_length(tooltip.supporting_text));
  return result == PLAINROOT_UI_RESULT_OK;
}

plainroot_ui_widget* preview_text_input(plainroot_ui_context* context, const Node& node) {
  if (node.kind == Kind::text_area)
    return plainroot_ui_text_area_create_v1(context, node.value.data(), text_length(node.value),
        node.placeholder.data(), text_length(node.placeholder), node.max_bytes,
        node.visible_lines, 0, nullptr, nullptr);
  const auto create = node.kind == Kind::search_field ? plainroot_ui_search_field_create_v1
      : node.kind == Kind::password_field ? plainroot_ui_password_field_create_v1 : plainroot_ui_text_field_create_v1;
  return create(context, node.value.data(), text_length(node.value),
      node.placeholder.data(), text_length(node.placeholder), node.max_bytes, 0, nullptr, nullptr);
}

plainroot_ui_widget* preview_table(plainroot_ui_context* context, const Node& node) {
  std::vector<plainroot_ui_table_column_v1> columns;
  std::vector<plainroot_ui_table_cell_v1> cells;
  for (const auto& column : node.table.columns) {
    columns.push_back({sizeof(plainroot_ui_table_column_v1), column.header.data(),
        text_length(column.header), static_cast<float>(column.width_weight)});
    cells.push_back({sizeof(plainroot_ui_table_cell_v1), column.sample.data(), text_length(column.sample)});
  }
  plainroot_ui_widget* table = nullptr;
  const auto count = static_cast<uint32_t>(columns.size());
  auto viewport = own_widget(plainroot_toolkit_model_table_create_v1(
      context, columns.data(), count, node.label.data(), text_length(node.label), node.flex, &table));
  if (!viewport) return nullptr;
  if (std::ranges::any_of(node.table.columns, [](const TableColumn& column) { return !column.sample.empty(); }) &&
      plainroot_ui_table_set_rows_v1(table, cells.data(), 1, count) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return viewport.release();
}

auto select_authored_page(Kind kind) {
  if (kind == Kind::tabs) return plainroot_ui_tabs_set_active_v1;
  if (kind == Kind::carousel) return plainroot_ui_carousel_set_active_v1;
  return plainroot_ui_view_switcher_set_active_v1;
}

plainroot_ui_widget* preview_layout(plainroot_ui_context* context, const Node& node) {
  switch (node.kind) {
    case Kind::repeat:
      return plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, node.spacing, node.flex);
    case Kind::form_field:
      return plainroot_ui_form_field_create_v1(context, node.label.data(), text_length(node.label),
          node.form_description.data(), text_length(node.form_description), node.form_spacing, node.flex);
    case Kind::row:
    case Kind::column:
      return plainroot_ui_box_create_v1(context, node.kind == Kind::row ? PLAINROOT_UI_AXIS_HORIZONTAL
                                                                      : PLAINROOT_UI_AXIS_VERTICAL,
                                        node.spacing, 1);
    case Kind::list:
      return plainroot_ui_list_create_v1(context, node.flex);
    case Kind::list_item: {
      auto item = own_widget(plainroot_ui_list_item_create_v1(context, node.flex));
      const auto* variant = appearance_option(node);
      if (!item || (variant && plainroot_ui_list_item_set_variant_v1(item.get(), variant->value) !=
                                  PLAINROOT_UI_RESULT_OK))
        return nullptr;
      return item.release();
    }
    case Kind::padding:
      return plainroot_ui_padding_create_v1(context, node.padding, node.padding, node.padding, node.padding, 1);
    case Kind::card: {
      const auto* variant = appearance_option(node);
      return plainroot_ui_card_create_v1(context, variant ? variant->value : card_variants.front().value, 1);
    }
    case Kind::callout: {
      const auto* tone = appearance_option(node);
      return plainroot_ui_callout_create_v1(context, tone ? tone->value : callout_tones.front().value, 1);
    }
    case Kind::scroll:
      return plainroot_ui_vertical_scroll_area_create_v1(context, node.viewport_width, node.viewport_height, 1);
    case Kind::horizontal_scroll:
    case Kind::scroll_area: {
      auto scroll = own_widget(node.kind == Kind::horizontal_scroll
          ? plainroot_ui_horizontal_scroll_area_create_v1(context, node.viewport_width, 0)
          : plainroot_ui_scroll_area_create_v1(context, node.viewport_width, node.viewport_height, 0));
      if (!scroll ||
          plainroot_ui_scroll_area_set_keyboard_navigation_v1(scroll.get(), 1) != PLAINROOT_UI_RESULT_OK ||
          (node.content_width != 0 && plainroot_ui_scroll_area_set_content_size_v1(
               scroll.get(), node.content_width, node.content_height) != PLAINROOT_UI_RESULT_OK))
        return nullptr;
      return scroll.release();
    }
    case Kind::adaptive_grid:
      return plainroot_ui_adaptive_grid_create_v1(context, node.minimum_width, node.columns,
                                                  node.spacing, node.spacing, 1);
    case Kind::grid:
      return plainroot_ui_grid_create_v1(context, node.columns, node.spacing, node.row_spacing, 0);
    case Kind::wrap:
      return plainroot_ui_wrap_create_v1(context, node.spacing, node.row_spacing, 0);
    case Kind::adaptive_box:
      return plainroot_ui_adaptive_box_create_v1(context, compact_axis.selected(node)->value,
          expanded_axis.selected(node)->value, node.breakpoint, node.spacing, 0);
    case Kind::alignment:
      return plainroot_ui_alignment_create_v1(context, horizontal_alignment.selected(node)->value,
          vertical_alignment.selected(node)->value, 0);
    case Kind::centered_row:
      return plainroot_ui_centered_row_create_v1(context, node.spacing, 0);
    case Kind::overlay:
      return plainroot_ui_overlay_create_v1(context, 0);
    case Kind::toolbar: {
      auto toolbar = own_widget(plainroot_ui_toolbar_create_v1(context,
          node.label.data(), text_length(node.label), node.flex));
      if (!toolbar || plainroot_ui_toolbar_set_end_slot_v1(
            toolbar.get(), toolbar_last_item.selected(node)->value) != PLAINROOT_UI_RESULT_OK)
        return nullptr;
      return toolbar.release();
    }
    case Kind::split_pane:
      return plainroot_ui_split_pane_create_v1(context, split_axis.selected(node)->value,
          node.first_percent / 100.0F, node.first_minimum, node.second_minimum,
          node.divider_size, node.flex);
    case Kind::tabs:
      return plainroot_ui_tabs_create_v1(context, node.flex);
    case Kind::tab_page:
      return plainroot_ui_tab_create_v1(context, node.label.data(), text_length(node.label));
    case Kind::view_switcher:
      return plainroot_ui_view_switcher_create_v1(context, node.flex);
    case Kind::carousel: {
      const plainroot_ui_carousel_options_v1 options{sizeof(options), node.previous_label.data(),
          text_length(node.previous_label), node.next_label.data(), text_length(node.next_label),
          node.label.data(), text_length(node.label)};
      return plainroot_ui_carousel_create_v1(context, &options, node.flex);
    }
    case Kind::disclosure:
      return plainroot_ui_disclosure_create_v1(context, node.label.data(), text_length(node.label),
                                                node.expanded, node.flex, nullptr, nullptr);
    case Kind::responsive:
      return plainroot_ui_view_switcher_create_v1(context, 1);
    default: return nullptr;
  }
}

}  // namespace

bool LivePreview::initialize(plainroot_ui_context* context, plainroot_ui_widget* parent,
                             plainroot_ui_widget_input_fn input, void* owner) {
  context_ = context;
  input_ = input;
  owner_ = owner;
  host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  return add_child(parent, host_);
}

bool LivePreview::append_node(plainroot_ui_widget* root, const Node& node) {
  const auto size = text_length(node.label);
  switch (node.kind) {
    case Kind::row_selection:
      return add_child(root, plainroot_ui_checkbox_create_v1(context_, node.label.data(), size,
          node.checked, node.flex, nullptr, nullptr));
    case Kind::table:
      return add_child(root, preview_table(context_, node));
    case Kind::image: {
      const auto sample = std::ranges::find(image_samples_, node.image_resource, &ImageSample::resource);
      const auto info = sample == image_samples_.end() ? PreviewImage{} : sample->image;
      const auto* fit = appearance_option(node);
      if (info.id == 0 && plainroot_ui_widget_set_surface_color_role_v1(
              root, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_HIGH_V3) != PLAINROOT_UI_RESULT_OK)
        return false;
      return add_child(root, plainroot_ui_image_create_v2(context_, info.id, info.width,
          info.height, node.image_width, node.image_height,
          (fit ? fit : &image_fits.front())->value,
          node.decorative ? nullptr : node.label.data(), node.decorative ? 0 : size, node.decorative, node.flex));
    }
    case Kind::icon: {
      const auto* color = appearance_option(node);
      return add_child(root, plainroot_ui_icon_create_v2(context_, bundled_icon_id(node.icon),
          node.icon_size, (color ? color : &icon_colors.front())->value,
          node.decorative ? nullptr : node.label.data(), node.decorative ? 0 : size, node.decorative, node.flex));
    }
    case Kind::link:
      return add_child(root, plainroot_ui_link_create_v1(context_, node.label.data(), size,
          node.action.data(), text_length(node.action), node.flex,
          [](void*, const char*, uint32_t) {}, nullptr));
    case Kind::rich_text: {
      auto widget = own_widget(plainroot_ui_rich_text_create_v1(context_, 0, node.flex));
      std::vector<plainroot_ui_rich_text_span_v1> spans;
      spans.reserve(node.spans.size());
      const plainroot_ui_link_activated_fn inactive = [](void*, const char*, uint32_t) {};
      for (const auto& span : node.spans)
        spans.push_back({sizeof(plainroot_ui_rich_text_span_v1), span.text.data(), text_length(span.text),
            PLAINROOT_UI_COLOR_ON_SURFACE_V3, rich_text_style(span.style)->value,
            span.action.data(), text_length(span.action), span.action.empty() ? nullptr : inactive, nullptr});
      return name_widget(widget.get(), node.label) &&
          plainroot_ui_rich_text_append_spans_v1(widget.get(), spans.data(), spans.size()) ==
              PLAINROOT_UI_RESULT_OK &&
          add_child(root, widget.release());
    }
    case Kind::date_picker:
    case Kind::time_picker:
      return add_child(root, create_preview_picker(context_, node));
    case Kind::pagination: {
      auto paged = own_widget(plainroot_ui_pagination_create_v1(context_,
          node.previous_label.data(), text_length(node.previous_label),
          node.next_label.data(), text_length(node.next_label),
          node.label.data(), size, node.flex, nullptr, nullptr));
      return paged && plainroot_ui_pagination_set_page_count_v1(paged.get(), node.page_count) == PLAINROOT_UI_RESULT_OK &&
          plainroot_ui_pagination_set_page_v1(paged.get(), node.page_index) == PLAINROOT_UI_RESULT_OK &&
          add_child(root, paged.release());
    }
    case Kind::label: {
      auto widget = own_widget(label(context_, node.label));
      const auto* option = appearance_option(node);
      return (!option || plainroot_ui_label_set_typography_v1(widget.get(), option->value) ==
          PLAINROOT_UI_RESULT_OK) && add_child(root, widget.release());
    }
    case Kind::paragraph: {
      auto paragraph = own_widget(plainroot_ui_rich_text_create_v1(context_, 0, 0));
      return paragraph && plainroot_ui_rich_text_append_v1(paragraph.get(), node.value.data(),
          text_length(node.value), PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0, nullptr, 0, nullptr, nullptr) ==
          PLAINROOT_UI_RESULT_OK && add_child(root, paragraph.release());
    }
    case Kind::code_block: {
      auto block = own_widget(plainroot_ui_code_block_create_v1(context_, node.value.data(),
          text_length(node.value), node.viewport_width, node.visible_lines, node.flex));
      return block && plainroot_ui_widget_set_accessible_name_v1(block.get(), node.label.data(), size) ==
          PLAINROOT_UI_RESULT_OK && add_child(root, block.release());
    }
    case Kind::progress_indicator: {
      const auto* shape = appearance_option(node);
      auto progress = own_widget(plainroot_ui_progress_indicator_create_v1(context_,
          shape ? shape->value : progress_shapes.front().value, !node.indeterminate,
          static_cast<float>(node.progress_percent) / 100.0F, node.flex));
      return progress && plainroot_ui_widget_set_accessible_name_v1(progress.get(), node.label.data(), size) ==
          PLAINROOT_UI_RESULT_OK &&
          (!node.indeterminate || plainroot_ui_progress_indicator_set_running_v1(progress.get(), 0) ==
              PLAINROOT_UI_RESULT_OK) && add_child(root, progress.release());
    }
    case Kind::text_field:
    case Kind::search_field:
    case Kind::password_field:
    case Kind::text_area:
    case Kind::validated_text: {
      const bool required = node.kind == Kind::validated_text;
      auto group = own_widget(required ? plainroot_ui_form_field_create_v1(context_, node.label.data(),
          size, nullptr, 0, 8, 0)
          : plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 4, 0));
      if (!required && !add_child(group.get(), label(context_, node.label))) return false;
      auto* field = preview_text_input(context_, node);
      return add_child(group.get(), field) &&
          plainroot_ui_widget_set_accessible_name_v1(field, node.label.data(), size) ==
              PLAINROOT_UI_RESULT_OK && add_child(root, group.release());
    }
    case Kind::toggle:
      return add_child(root, plainroot_ui_switch_create_v1(
          context_, node.label.data(), size, node.checked, 0.0F, nullptr, nullptr));
    case Kind::checkbox:
      return add_child(root, plainroot_ui_checkbox_create_v1(
          context_, node.label.data(), size, node.checked, 0.0F, nullptr, nullptr));
    case Kind::navigation_drawer: {
      auto drawer = own_widget(plainroot_ui_navigation_drawer_create_v1(context_, node.flex, nullptr, nullptr));
      if (!name_widget(drawer.get(), node.label) ||
          plainroot_ui_navigation_drawer_set_compact_v1(drawer.get(), node.selection.compact) != PLAINROOT_UI_RESULT_OK)
        return false;
      for (const auto& option : node.selection.options)
        if (!add_child(drawer.get(), plainroot_ui_navigation_drawer_item_create_v2(context_,
              option.label.data(), text_length(option.label), option.value, bundled_icon_id(option.icon), 0)))
          return false;
      return plainroot_ui_navigation_drawer_set_value_v1(drawer.get(), node.selection.initial) ==
          PLAINROOT_UI_RESULT_OK && add_child(root, drawer.release());
    }
    case Kind::dropdown:
    case Kind::radio_group:
    case Kind::list_box:
    case Kind::button_group: {
      auto group = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 4, node.flex));
      auto create_option = plainroot_ui_list_box_option_create_v1;
      auto select = plainroot_ui_dropdown_set_value_v1;
      auto control = own_widget(nullptr);
      switch (node.kind) {
        case Kind::radio_group:
          control.reset(plainroot_ui_radio_group_create_v1(context_, node.spacing, node.flex, nullptr, nullptr));
          create_option = plainroot_ui_radio_button_create_v1;
          select = plainroot_ui_radio_group_set_value_v1;
          break;
        case Kind::list_box:
          control.reset(plainroot_ui_list_box_create_v1(context_, node.spacing, node.flex, nullptr, nullptr));
          select = plainroot_ui_list_box_set_value_v1;
          break;
        case Kind::button_group:
          control.reset(plainroot_ui_button_group_create_v1(context_, node.flex, nullptr, nullptr));
          create_option = plainroot_ui_button_group_option_create_v1;
          select = plainroot_ui_button_group_set_value_v1;
          break;
        default:
          control.reset(plainroot_ui_dropdown_create_v1(context_, node.label.data(), size, 0, nullptr, nullptr));
          break;
      }
      if (!add_child(group.get(), label(context_, node.label)) || !name_widget(control.get(), node.label))
        return false;
      for (const auto& option : node.selection.options) {
        const auto length = text_length(option.label);
        auto* item = option.icon.empty() ? create_option(context_, option.label.data(), length, option.value, 0)
            : plainroot_ui_button_group_option_create_v2(context_, option.label.data(), length,
                  option.value, bundled_icon_id(option.icon), 0);
        if (!add_child(control.get(), item)) return false;
      }
      return select(control.get(), node.selection.initial) == PLAINROOT_UI_RESULT_OK &&
          add_child(group.get(), control.release()) && add_child(root, group.release());
    }
    case Kind::assist_chip:
    case Kind::filter_chip:
    case Kind::suggestion_chip:
    case Kind::input_chip: {
      const auto* face = chip_face(node.kind);
      auto chip = own_widget(face ? plainroot_ui_chip_create_v2(context_, face->value, node.label.data(), size,
              node.checked, node.kind == Kind::filter_chip && !node.hide_selection_indicator, node.flex, nullptr, nullptr)
          : plainroot_ui_input_chip_create_v1(context_, node.label.data(), size, node.flex,
                [](void*, plainroot_ui_widget*) {}, nullptr));
      const auto& badge = node.badge;
      return chip && (badge.description.empty() || plainroot_ui_widget_set_badge_v1(chip.get(),
          badge.label.empty() ? PLAINROOT_UI_BADGE_DOT : PLAINROOT_UI_BADGE_LABEL,
          badge.label.data(), text_length(badge.label), badge.description.data(), text_length(badge.description)) ==
              PLAINROOT_UI_RESULT_OK) && add_child(root, chip.release());
    }
    case Kind::button:
    case Kind::split_button:
    case Kind::icon_button:
    case Kind::toggle_icon_button:
    case Kind::fab:
    case Kind::extended_fab: {
      const auto* option = appearance_option(node);
      const auto icon = bundled_icon_id(node.icon);
      auto widget = own_widget(nullptr);
      if (node.kind == Kind::icon_button) {
        widget.reset(plainroot_ui_icon_button_create_v1(context_, icon,
            node.label.data(), size, node.flex, nullptr, nullptr));
      } else if (node.kind == Kind::toggle_icon_button) {
        widget.reset(plainroot_ui_toggle_icon_button_create_v1(context_, icon,
            node.label.data(), size, node.checked, node.flex, nullptr, nullptr));
      } else if (node.kind == Kind::fab) {
        widget.reset(plainroot_ui_fab_create_v1(context_, icon, node.label.data(), size,
            option ? option->value : fab_sizes.front().value, node.flex, nullptr, nullptr));
      } else if (node.kind == Kind::extended_fab) {
        widget.reset(plainroot_ui_extended_fab_create_v1(context_, icon,
            node.label.data(), size, node.flex, nullptr, nullptr));
      } else if (node.kind == Kind::split_button) {
        widget.reset(plainroot_ui_split_button_create_v1(context_, node.label.data(), size, node.flex,
            nullptr, [](void*, plainroot_ui_widget*) {}, nullptr));
      } else {
        widget.reset(plainroot_ui_button_create_v1(context_, node.label.data(), size, 0, nullptr, nullptr));
      }
      if ((node.kind == Kind::button || node.kind == Kind::split_button) && option &&
          plainroot_ui_button_set_style_v1(widget.get(), option->value) != PLAINROOT_UI_RESULT_OK) return false;
      const auto& badge = node.badge;
      return widget && (badge.description.empty() || plainroot_ui_widget_set_badge_v1(widget.get(),
              badge.label.empty() ? PLAINROOT_UI_BADGE_DOT : PLAINROOT_UI_BADGE_LABEL,
              badge.label.data(), text_length(badge.label), badge.description.data(),
              text_length(badge.description)) == PLAINROOT_UI_RESULT_OK) && add_child(root, widget.release());
    }
    case Kind::slot:
      return add_child(root, label(context_, node.label)) &&
          add_child(root, label(context_, node.value, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3));
    case Kind::slider:
    case Kind::number_stepper: {
      const auto create = node.kind == Kind::slider ? plainroot_ui_slider_create_v1
                                                    : plainroot_ui_number_stepper_create_v1;
      return add_child(root, create(context_, node.label.data(), size, node.numeric.minimum,
          node.numeric.maximum, node.numeric.step, node.numeric.initial, 0, nullptr, nullptr));
    }
    case Kind::markdown:
      if (!add_child(root, label(context_, node.label))) return false;
#ifdef DESIGNER_WITH_MARKDOWN
      if (!node.value.empty()) {
        plainroot_ui_widget* markdown = nullptr;
        if (plainroot_ui_mdviewer_create_v1(context_, node.value.data(),
              text_length(node.value), nullptr, &markdown) == PLAINROOT_UI_RESULT_OK)
          return add_child(root, markdown);
      }
      return add_child(root, label(context_, _("Enter sample Markdown in the inspector.")));
#else
      return add_child(root, label(context_, _("Markdown preview is unavailable.")));
#endif
    default: return false;
  }
}

void LivePreview::set_viewport_size(unsigned width, unsigned height) {
  viewport_width_ = width;
  viewport_height_ = height;
  if (content_) (void)plainroot_ui_widget_set_minimum_size_v1(content_, 0, height);
  for (const auto& branch : branches_)
    (void)plainroot_ui_view_switcher_set_active_v1(branch.widget, width < branch.breakpoint ? 0 : 1);
}

std::optional<LivePreview::ResponsiveState> LivePreview::responsive_state() const {
  if (branches_.empty()) return std::nullopt;
  const ResponsiveBranch* nearest = nullptr;
  const ResponsiveBranch* hidden_by = nullptr;
  NodeId child = 0;
  for (auto item = std::ranges::find(items_, selected_, &DesignWidget::id); item != items_.end();
       item = std::ranges::find(items_, item->parent, &DesignWidget::id)) {
    const auto branch = std::ranges::find(branches_, item->id, &ResponsiveBranch::id);
    if (branch != branches_.end()) {
      if (!nearest) nearest = &*branch;
      const bool wide = viewport_width_ >= branch->breakpoint;
      const bool in_narrow_branch = child == branch->narrow_child;
      if (child && in_narrow_branch == wide) hidden_by = &*branch;
    }
    child = item->id;
  }
  const auto& branch = hidden_by ? *hidden_by : nearest ? *nearest : branches_.front();
  return ResponsiveState{branch.label, branch.breakpoint, viewport_width_ >= branch.breakpoint,
                         hidden_by != nullptr};
}

void LivePreview::set_show_outlines(bool show) {
  show_outlines_ = show;
  for (const auto& item : items_) style_frame(item, false);
}

void LivePreview::set_selection(NodeId id) {
  const auto previous = std::exchange(selected_, id);
  reveal_selection();
  if (previous == id) return;
  for (const auto& item : items_)
    if (item.id == previous || item.id == id) style_frame(item, false);
}

void LivePreview::reveal_selection() const {
  std::vector<NodeId> open_disclosures;
  const plainroot_ui_widget* selected_menu = nullptr;
  auto current = std::ranges::find(items_, selected_, &DesignWidget::id);
  while (current != items_.end()) {
    if (current->menu_details) selected_menu = current->menu_details;
    if (current->parent == 0) break;
    const auto parent = std::ranges::find(items_, current->parent, &DesignWidget::id);
    if (parent == items_.end()) break;
    if (has_authored_pages(parent->kind)) {
      const auto index = std::count_if(items_.begin(), current, [&](const auto& item) {
        return item.parent == parent->id;
      });
      (void)select_authored_page(parent->kind)(parent->widget, static_cast<uint32_t>(index));
    }
    if (parent->kind == Kind::disclosure && current->id != parent->header_action)
      open_disclosures.push_back(parent->id);
    current = parent;
  }
  for (const auto& item : items_) {
    if (item.kind == Kind::disclosure)
      (void)plainroot_ui_disclosure_set_expanded_v1(item.widget,
          item.expanded || std::ranges::find(open_disclosures, item.id) != open_disclosures.end());
    if (item.menu_details)
      (void)plainroot_ui_widget_set_visible_v1(item.menu_details, item.menu_details == selected_menu);
  }
}

void LivePreview::set_drop_indicator(plainroot_ui_widget* widget, bool active) const {
  const auto item = std::ranges::find(items_, widget, &DesignWidget::widget);
  if (item != items_.end()) style_frame(*item, active);
}

void LivePreview::style_frame(const DesignWidget& item, bool dropping) const {
  const std::string_view classes = dropping ? "drop-target"
      : item.id == selected_ ? "widget-selected"
      : show_outlines_ ? "widget-outline" : "";
  if (item.kind == Kind::app_bar) {
    const std::string decorated = classes.empty() ? "app-bar" : "app-bar " + std::string(classes);
    (void)plainroot_ui_widget_set_style_classes_v1(item.widget, decorated.data(), text_length(decorated));
    return;
  }
  (void)plainroot_ui_widget_set_style_classes_v1(item.widget, classes.data(), text_length(classes));
}

bool LivePreview::append_nodes(plainroot_ui_widget* parent, const Document& document, NodeId parent_id,
                               std::vector<DesignWidget>& items,
                               std::vector<ResponsiveBranch>& branches) {
  const auto* parent_node = find_node(document, parent_id);
  const bool form_input = parent_node && parent_node->kind == Kind::form_field;
  for (const Node* node : children_of(document, parent_id)) {
    if (node->kind == Kind::app_bar || node->kind == Kind::menu_button) {
      if (!append_chrome(parent, document, *node, items, parent_node && parent_node->kind == Kind::carousel))
        return false;
      continue;
    }
    const bool layout = is_layout(node->kind);
    const bool divider = node->kind == Kind::divider;
    const bool direct_layout = has_layout_name(node->kind);
    const auto* axis = divider ? appearance_option(*node) : nullptr;
    auto frame = own_widget(nullptr);
    if (form_input) {
      frame.reset(preview_text_input(context_, *node));
      if (plainroot_ui_widget_set_enabled_v1(frame.get(), 0) != PLAINROOT_UI_RESULT_OK) return false;
    } else if (divider) {
      frame.reset(plainroot_ui_divider_create_v1(context_,
          axis ? axis->value : divider_orientations.front().value, PLAINROOT_UI_COLOR_OUTLINE_VARIANT_V3, 0));
    } else if (direct_layout) {
      frame.reset(preview_layout(context_, *node));
    } else {
      frame.reset(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0,
                                            node->kind == Kind::scroll ? 1 : node->flex));
    }
    auto* body = frame.get();
    if (!form_input && !divider && !direct_layout) {
      body = layout ? preview_layout(context_, *node)
          : plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 4, 0);
      if (!add_child(frame.get(), body) ||
          ((layout || ((has_selection_options(node->kind) || supports_icon(node->kind) || is_chip(node->kind) ||
                        node->kind == Kind::code_block ||
                        node->kind == Kind::progress_indicator || node->kind == Kind::pagination ||
                        is_date_time_picker(node->kind) || node->kind == Kind::link ||
                        node->kind == Kind::rich_text || node->kind == Kind::table || node->kind == Kind::row_selection ||
                        is_media(node->kind)) &&
                       node->flex != 0)) &&
           plainroot_ui_widget_set_flex_v1(body, 1) != PLAINROOT_UI_RESULT_OK))
        return false;
    }
    if (!name_widget(frame.get(), node->label) || !set_preview_tooltip(frame.get(), node->tooltip) ||
        plainroot_ui_widget_set_input_callbacks_v1(frame.get(), input_, nullptr, nullptr, owner_) !=
            PLAINROOT_UI_RESULT_OK)
      return false;
    items.push_back({node->id, frame.get(), node->parent, node->kind, node->header_action, node->expanded});
    style_frame(items.back(), false);
    if (layout) {
      const auto children = children_of(document, node->id);
      const bool responsive = node->kind == Kind::responsive && children.size() == 2;
      if (responsive) branches.push_back({node->id, body, children.front()->id, node->breakpoint, node->label});
      if (node->kind == Kind::list && children.empty()) {
        auto placeholder = own_widget(plainroot_ui_list_item_create_v1(context_, 0));
        if (!add_child(placeholder.get(), label(context_, _("Empty layout"))) ||
            !add_child(body, placeholder.release())) return false;
      }
      if (node->kind != Kind::split_pane && node->kind != Kind::tabs &&
          node->kind != Kind::carousel && node->kind != Kind::list && children.empty() &&
          !add_child(body, label(context_, _("Empty layout")))) return false;
      if (!append_nodes(body, document, node->id, items, branches)) return false;
      if (node->kind == Kind::form_field && !node->required_message.empty() && children.front()->value.empty() &&
          plainroot_ui_form_field_set_error_v1(body, node->required_message.data(),
              text_length(node->required_message)) != PLAINROOT_UI_RESULT_OK) return false;
      if (node->header_action != 0) {
        const auto action = std::ranges::find(items, node->header_action, &DesignWidget::id);
        if (action == items.end() || plainroot_ui_disclosure_set_header_action_v1(body, action->widget) !=
                                      PLAINROOT_UI_RESULT_OK)
          return false;
      }
      if (has_authored_pages(node->kind) && !children.empty()) {
        if (select_authored_page(node->kind)(body, static_cast<uint32_t>(initial_page_index(document, *node))) !=
            PLAINROOT_UI_RESULT_OK) return false;
      }
      if (node->kind == Kind::carousel) {
        if (plainroot_ui_carousel_set_navigation_enabled_v1(body, 0) != PLAINROOT_UI_RESULT_OK ||
            plainroot_ui_widget_set_input_callbacks_v1(body, input_, nullptr, nullptr, owner_) != PLAINROOT_UI_RESULT_OK ||
            (children.empty() && plainroot_ui_widget_set_minimum_size_v1(body, 0, 40) != PLAINROOT_UI_RESULT_OK))
          return false;
      }
      if (node->kind == Kind::split_pane) {
        for (std::size_t index = children.size(); index < 2; ++index)
          if (!add_child(body, label(context_, _("Empty pane")))) return false;
      }
      if (responsive) {
        if (plainroot_ui_view_switcher_set_active_v1(body, viewport_width_ < node->breakpoint ? 0 : 1) !=
            PLAINROOT_UI_RESULT_OK) return false;
      }
    } else if (!form_input && !divider && (plainroot_ui_widget_set_enabled_v1(body, 0) != PLAINROOT_UI_RESULT_OK ||
                           !append_node(body, *node))) {
      return false;
    }
    if (parent_node && parent_node->kind == Kind::carousel) {
      if (plainroot_ui_carousel_add_slide_v1(parent, frame.get()) != PLAINROOT_UI_RESULT_OK) return false;
      (void)frame.release();
    } else if (!add_child(parent, frame.release())) return false;
  }
  return true;
}

void LivePreview::resolve_emphasis(const Document& design) {
  constexpr uint32_t emphasis = PLAINROOT_UI_RICH_TEXT_BOLD | PLAINROOT_UI_RICH_TEXT_ITALIC;
  constexpr std::array<uint32_t, 3> styles{PLAINROOT_UI_RICH_TEXT_BOLD, PLAINROOT_UI_RICH_TEXT_ITALIC, emphasis};
  plainroot_toolkit_font_resolver_options_v1 options{};
  options.struct_size = sizeof(options);
  options.language = language_.c_str();
  for (std::size_t index = 0; index < styles.size(); ++index) {
    if (attempted_emphasis_[index]) continue;
    const bool needed = std::ranges::any_of(design.nodes, [&](const Node& node) {
      return std::ranges::any_of(node.spans, [&](const RichSpan& span) {
        return (rich_text_style(span.style)->value & emphasis) == styles[index];
      });
    });
    if (needed) {
      attempted_emphasis_[index] = true;
      (void)plainroot_toolkit_ui_context_load_emphasis_v1(context_, &options, styles[index]);
    }
  }
}

bool LivePreview::update(const Document& design, NodeId selection) {
  resolve_emphasis(design);
  auto next = own_widget(plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, design.root_spacing, 0));
  if (!next || plainroot_ui_widget_set_minimum_size_v1(next.get(), 0, viewport_height_) != PLAINROOT_UI_RESULT_OK)
    return false;
  std::vector<DesignWidget> items;
  std::vector<ResponsiveBranch> branches;
  items.reserve(design.nodes.size());
  if (!append_nodes(next.get(), design, 0, items, branches)) return false;
  if (design.nodes.empty() &&
      !add_child(next.get(), label(context_, _("Add a widget to preview it here."))))
    return false;
  if (!replace_child(host_, content_, next.release())) return false;
  for (auto& sample : image_samples_)
    sample.used = !sample.resource.empty() && std::ranges::any_of(design.nodes, [&](const Node& node) {
      return node.kind == Kind::image && node.image_resource == sample.resource;
    });
  items_ = std::move(items);
  branches_ = std::move(branches);
  set_selection(selection);
  return true;
}

bool LivePreview::set_image_sample(plainroot_toolkit_window* window, std::string key, const std::string& path) {
  auto slot = std::ranges::find(image_samples_, key, &ImageSample::resource);
  if (slot == image_samples_.end())
    slot = std::ranges::find_if(image_samples_, [](const auto& candidate) { return !candidate.used; });
  if (slot == image_samples_.end()) return false;
  const auto image = upload_preview_image(window, path, slot->image.id);
  if (!image) return false;
  *slot = {std::move(key), *image, true};
  return true;
}

bool LivePreview::has_image_sample(std::string_view key) const {
  return std::ranges::find(image_samples_, key, &ImageSample::resource) != image_samples_.end();
}

void LivePreview::clear_image_sample(std::string_view key) {
  if (const auto slot = std::ranges::find(image_samples_, key, &ImageSample::resource); slot != image_samples_.end()) {
    slot->resource.clear();
    slot->used = false;
  }
}

void LivePreview::clear_image_samples() {
  // Keep reusable renderer handles until window teardown. A submitted frame
  // can still refer to the previous image after the preview tree is replaced.
  for (auto& sample : image_samples_) {
    sample.resource.clear();
    sample.used = false;
  }
}

}  // namespace plainroot::designer
