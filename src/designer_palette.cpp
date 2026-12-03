#include "designer_ui.hpp"

#include "builtin_widgets.hpp"
#include "designer_ui_helpers.hpp"

#include <unicode/unistr.h>

namespace plainroot::designer {
namespace {

icu::UnicodeString folded(std::string_view text) {
  return icu::UnicodeString::fromUTF8(icu::StringPiece(text.data(), text_length(text))).foldCase();
}

plainroot_ui_widget* attach_panel(plainroot_ui_context* context, plainroot_ui_widget* parent,
                                 plainroot_ui_widget*& panel, std::string_view name, float width) {
  panel = plainroot_ui_vertical_scroll_area_create_v1(context, width, 0, 0);
  auto* padding = plainroot_ui_padding_create_v1(context, 12, 12, 12, 12, 0);
  auto* column = plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  if (!add_child(parent, panel) || !name_widget(panel, name) || !add_child(panel, padding) ||
      !add_child(padding, column))
    return nullptr;
  (void)plainroot_ui_widget_set_corner_radius_v1(panel, 12);
  (void)plainroot_ui_widget_set_surface_color_role_v1(panel, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_LOW_V3);
  return column;
}

}  // namespace

bool DesignerUi::build_start_panel(plainroot_ui_widget* parent) {
  auto* column = attach_panel(context_, parent, start_panel_, _("Widget panel"), widgets_panel_width);
  if (!column) return false;
  palette_scroll_ = plainroot_ui_vertical_scroll_area_create_v1(context_, 260, 196, 1);
  auto* palette = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 12, 0);
  const std::string_view search = _("Search widgets");
  palette_search_ = plainroot_ui_search_field_create_v1(context_, "", 0, search.data(),
      text_length(search), maximum_label_bytes, 0, palette_changed, this);
  palette_empty_ = label(context_, _("No matching widgets."));
  insertion_hint_ = label(context_, "", PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  if (!add_child(column, palette_search_) || !name_widget(palette_search_, search) ||
      !add_child(column, insertion_hint_) || !add_child(column, palette_scroll_) ||
      !name_widget(palette_scroll_, _("Widget palette")) ||
      !add_child(palette_scroll_, palette) ||
      !add_child(column, palette_empty_) ||
      plainroot_ui_widget_set_visible_v1(palette_empty_, 0) != PLAINROOT_UI_RESULT_OK)
    return false;
  struct Entry {
    Command command;
    std::string_view caption;
    std::string_view description;
  };
  const auto builtin = [](Command command, SlotPreview preview, Kind kind = Kind::slot) {
    const auto& descriptor = builtin_widget(preview, kind);
    return Entry{command, descriptor.name, descriptor.description};
  };
  const auto group = [&](std::string_view title, std::initializer_list<Entry> entries) {
    auto* section = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 4, 0);
    auto* items = plainroot_ui_navigation_drawer_create_v1(context_, 0, palette_activated, this);
    if (!add_child(palette, section) || !add_child(section, heading(context_, title)) ||
        !add_child(section, items) || !name_widget(items, title)) return false;
    palette_groups_.push_back({section, std::string(title), {}});
    auto& category = palette_groups_.back();
    for (const auto& [command, caption, description] : entries) {
      if (!build_palette_item(items, command, caption, description)) return false;
      category.items.push_back({buttons_[static_cast<std::size_t>(command)], std::string(caption)});
    }
    return true;
  };
  if (!group(_("Text and media"), {
      {Command::add_label, _("Label"),
       _("Show a short line of text.")},
      {Command::add_paragraph, _("Paragraph"),
       _("Show body text that wraps to fit.")},
      {Command::add_link, _("Link"),
       _("Open a destination or run a named action.")},
      {Command::add_rich_text, _("Rich text"),
       _("Mix styled text and inline links.")},
      {Command::add_image, _("Image"),
       _("Display an image supplied by the application.")},
      {Command::add_icon, _("Icon"),
       _("Display a symbol from the bundled icon set.")},
      {Command::add_code_block, _("Code block"),
       _("Show selectable, read-only source code.")},
      builtin(Command::add_markdown, SlotPreview::empty, Kind::markdown),
  })) return false;
  if (!group(_("Inputs"), {
      {Command::add_field, _("Text field"),
       _("Enter a single line of text.")},
      {Command::add_form_field, _("Form field"),
       _("Give an input a label, hint, and error message.")},
      {Command::add_text_area, _("Text area"),
       _("Enter or edit several lines of text.")},
      {Command::add_search_field, _("Search field"),
       _("Enter a query and submit it with Enter.")},
      {Command::add_password_field, _("Password field"),
       _("Enter a password with its characters masked.")},
      {Command::add_dropdown, _("Dropdown"),
       _("Choose one option from a popup list.")},
      {Command::add_date_picker, _("Date picker"),
       _("Choose a calendar date.")},
      {Command::add_time_picker, _("Time picker"),
       _("Choose a time of day.")},
      {Command::add_radio_group, _("Radio group"),
       _("Choose one option from visible radio buttons.")},
      {Command::add_list_box, _("List box"),
       _("Choose one option from a visible list.")},
      {Command::add_button_group, _("Button group"),
       _("Choose one of several adjacent buttons.")},
      {Command::add_switch, _("Switch"),
       _("Turn a setting on or off.")},
      {Command::add_checkbox, _("Checkbox"),
       _("Mark or clear an independent choice.")},
      {Command::add_slider, _("Slider"),
       _("Drag to choose a value within a range.")},
      {Command::add_stepper, _("Number stepper"),
       _("Increase or decrease a number in fixed steps.")},
      {Command::add_required_field, _("Required text field"),
       _("Require a value and explain an empty input.")},
  })) return false;
  if (!group(_("Buttons and chips"), {
      {Command::add_button, _("Button"),
       _("Run a named action from a text button.")},
      {Command::add_icon_button, _("Icon button"),
       _("Run a named action from an icon.")},
      {Command::add_toggle_icon_button, _("Toggle icon button"),
       _("Toggle a state with an icon button.")},
      {Command::add_fab, _("Floating action button"),
       _("Highlight the main action with a prominent icon.")},
      {Command::add_extended_fab, _("Extended floating action button"),
       _("Highlight the main action with a text label.")},
      {Command::add_split_button, _("Split button"),
       _("Pair a primary action with a second action.")},
      {Command::add_assist_chip, _("Assist chip"),
       _("Offer a contextual shortcut.")},
      {Command::add_filter_chip, _("Filter chip"),
       _("Turn a filter on or off.")},
      {Command::add_suggestion_chip, _("Suggestion chip"),
       _("Offer a suggested next action.")},
      {Command::add_input_chip, _("Input chip"),
       _("Represent a value the user can remove.")},
  })) return false;
  if (!group(_("Navigation and menus"), {
      {Command::add_navigation_drawer, _("Navigation drawer"),
       _("Switch between application destinations.")},
      {Command::add_app_bar, _("App bar"),
       _("Show a screen title and its main controls.")},
      {Command::add_app_bar_action, _("App bar action"),
       _("Add an icon action inside an app bar.")},
      {Command::add_menu_button, _("Action menu"),
       _("Open a popup containing related commands.")},
      {Command::add_menu_item, _("Menu item"),
       _("Run a named command from a menu.")},
      {Command::add_menu_separator, _("Menu separator"),
       _("Divide a menu into groups of commands.")},
      {Command::add_submenu, _("Submenu"),
       _("Group related commands inside a menu.")},
      {Command::add_tabs, _("Tabs"),
       _("Switch between labeled pages.")},
      {Command::add_tab_page, _("Tab page"),
       _("Add a labeled page to a tab group.")},
      {Command::add_pagination, _("Pagination"),
       _("Move between numbered pages.")},
      {Command::add_carousel, _("Carousel"),
       _("Browse slides one at a time.")},
      {Command::add_view_switcher, _("View switcher"),
       _("Show one child view at a time.")},
  })) return false;
  if (!group(_("Layout"), {
      {Command::add_row, _("Row"),
       _("Arrange widgets side by side.")},
      {Command::add_column, _("Column"),
       _("Stack widgets vertically.")},
      {Command::add_padding, _("Padding"),
       _("Add space around one child.")},
      {Command::add_card, _("Card"),
       _("Group related content on a styled surface.")},
      {Command::add_callout, _("Callout"),
       _("Highlight a notice, warning, or error.")},
      {Command::add_divider, _("Divider"),
       _("Separate content with a line.")},
      {Command::add_scroll, _("Vertical scroll area"),
       _("Scroll tall content vertically.")},
      {Command::add_horizontal_scroll, _("Horizontal scroll area"),
       _("Scroll wide content horizontally.")},
      {Command::add_scroll_area, _("Two-axis scroll area"),
       _("Scroll content horizontally and vertically.")},
      {Command::add_fixed_grid, _("Fixed grid"),
       _("Arrange items in a fixed number of columns.")},
      {Command::add_grid, _("Adaptive grid"),
       _("Adjust the column count to available width.")},
      {Command::add_wrap, _("Wrap"),
       _("Start a new row when the current row fills.")},
      {Command::add_adaptive_box, _("Adaptive box"),
       _("Change how the same children are arranged at a breakpoint.")},
      {Command::add_alignment, _("Alignment"),
       _("Position or stretch one child.")},
      {Command::add_centered_row, _("Centered row"),
       _("Place content at the start, center, and end.")},
      {Command::add_overlay, _("Overlay"),
       _("Stack widgets on top of one another.")},
      {Command::add_toolbar, _("Toolbar"),
       _("Keep actions for the current view together.")},
      {Command::add_split_pane, _("Split pane"),
       _("Divide space with a movable divider.")},
      {Command::add_disclosure, _("Disclosure"),
       _("Expand or collapse content under a heading.")},
      {Command::add_responsive, _("Responsive view"),
       _("Use different content at narrow and wide widths.")},
  })) return false;
  if (!group(_("Lists and data"), {
      {Command::add_list, _("List"),
       _("Show an ordered collection of items.")},
      {Command::add_list_item, _("List item"),
       _("Compose a row inside a list.")},
      {Command::add_table, _("Table"),
       _("Show host data in named columns.")},
      {Command::add_repeat, _("Repeat"),
       _("Reuse a template for each item in a collection.")},
      {Command::add_row_selection, _("Row selection"),
       _("Mark an item in a repeated row template.")},
  })) return false;
  if (!group(_("Feedback and integration"), {
      {Command::add_progress_indicator, _("Progress indicator"),
       _("Show how far an operation has progressed.")},
      builtin(Command::add_slot, SlotPreview::empty),
      builtin(Command::add_workspace_tree, SlotPreview::workspace_tree),
      builtin(Command::add_editor_pane, SlotPreview::editor),
      builtin(Command::add_canvas, SlotPreview::canvas),
  })) return false;
  return true;
}

bool DesignerUi::build_palette_item(plainroot_ui_widget* parent, Command command, std::string_view caption,
                                   std::string_view description) {
  auto* item = plainroot_ui_navigation_drawer_item_create_v1(
      context_, caption.data(), text_length(caption), static_cast<std::int32_t>(command), 0);
  if (!add_child(parent, item) || plainroot_ui_widget_set_input_callbacks_v1(
          item, drag_input, nullptr, nullptr, this) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessibility_role_v1(
          item, PLAINROOT_UI_WIDGET_LIST_BOX_OPTION) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_rich_tooltip_v1(item, caption.data(), text_length(caption),
          description.data(), text_length(description)) != PLAINROOT_UI_RESULT_OK) return false;
  buttons_[static_cast<std::size_t>(command)] = item;
  return true;
}

void DesignerUi::palette_activated(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  std::int32_t value = 0;
  std::uint32_t has_value = 0;
  if (plainroot_ui_navigation_drawer_get_value_v1(widget, &value, &has_value) == PLAINROOT_UI_RESULT_OK &&
      has_value && value >= static_cast<std::int32_t>(Command::add_label) &&
      value <= static_cast<std::int32_t>(Command::add_icon))
    self.run(static_cast<Command>(value));
}

void DesignerUi::palette_changed(void* data, plainroot_ui_widget* widget) {
  auto& self = *static_cast<DesignerUi*>(data);
  const auto query = folded(field_text(widget));
  bool found = false;
  for (const auto& category : self.palette_groups_) {
    const bool category_matches = !query.isEmpty() && folded(category.title).indexOf(query) >= 0;
    bool category_found = false;
    for (const auto& item : category.items) {
      const bool match = query.isEmpty() || category_matches || folded(item.caption).indexOf(query) >= 0;
      (void)plainroot_ui_widget_set_visible_v1(item.widget, match);
      (void)plainroot_ui_widget_set_enabled_v1(item.widget, match);
      category_found |= match;
    }
    (void)plainroot_ui_widget_set_visible_v1(category.section, category_found);
    found |= category_found;
  }
  (void)plainroot_ui_widget_set_visible_v1(self.palette_scroll_, found);
  (void)plainroot_ui_scroll_area_set_offset_v1(self.palette_scroll_, 0, 0);
  (void)plainroot_ui_widget_set_visible_v1(self.palette_empty_, !found);
}

}  // namespace plainroot::designer
