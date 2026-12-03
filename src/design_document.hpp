#pragma once

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace plainroot::designer {

inline constexpr std::size_t maximum_nodes = 32;
inline constexpr std::size_t maximum_layout_depth = 12;
inline constexpr std::size_t maximum_label_bytes = 160;
inline constexpr std::size_t maximum_value_bytes = 2048;
inline constexpr std::size_t maximum_action_bytes = 64;
inline constexpr std::size_t maximum_project_id_bytes = 48;
inline constexpr std::size_t maximum_tooltip_support_bytes = 512;
inline constexpr std::size_t maximum_badge_label_bytes = 16;
inline constexpr std::size_t maximum_form_description_bytes = 512;
inline constexpr std::size_t maximum_document_bytes = 256 * 1024;
inline constexpr std::size_t maximum_selection_options = 64;
inline constexpr std::size_t maximum_rich_spans = 32;
inline constexpr std::size_t maximum_table_columns = 32;
inline constexpr std::size_t maximum_menu_levels = 3;
inline constexpr std::array table_key_types{std::string_view("text"), std::string_view("i64"), std::string_view("u64")};
inline constexpr std::array table_key_constants{
    std::string_view("PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT"),
    std::string_view("PLAINROOT_TOOLKIT_MODEL_VALUE_I64"),
    std::string_view("PLAINROOT_TOOLKIT_MODEL_VALUE_U64")};
inline constexpr unsigned maximum_scroll_extent = 4096;

using NodeId = std::int32_t;

enum class Kind {
  label, text_field, toggle, button, markdown, row, column, padding, scroll, adaptive_grid,
  responsive, slider, number_stepper, validated_text, slot, paragraph, text_area, dropdown,
  checkbox, card, callout, divider, horizontal_scroll, scroll_area, grid, wrap, adaptive_box,
  alignment, centered_row, overlay, toolbar, split_pane, tabs, tab_page, view_switcher, disclosure,
  radio_group, list_box, button_group, search_field, password_field, code_block, progress_indicator,
  icon_button, toggle_icon_button, fab, extended_fab, split_button, form_field, pagination, carousel,
  assist_chip, filter_chip, suggestion_chip, input_chip,
  date_picker, time_picker,
  link, rich_text,
  image, icon, list, list_item, table, repeat, row_selection, navigation_drawer,
  app_bar, app_bar_action, menu_button, menu_item, menu_separator, submenu,
};

enum class SlotPreview { empty, workspace_tree, editor, canvas };

// Only named, built-in preview adapters are serialized. The slot ID still
// defines the attachment in both generated targets.
inline constexpr std::array<std::string_view, 4> slot_preview_tokens{"", "workspace_tree", "editor", "canvas"};

struct NumericProperties {
  double minimum = 0;
  double maximum = 100;
  double step = 1;
  double initial = 50;
  std::string key;

  bool operator==(const NumericProperties&) const = default;
};

struct SelectionOption {
  std::int32_t value;
  std::string label;
  std::string icon{};
  std::string route{};

  bool operator==(const SelectionOption&) const = default;
};

struct SelectionProperties {
  std::vector<SelectionOption> options;
  std::int32_t initial = 0;
  bool compact = false;

  bool operator==(const SelectionProperties&) const = default;
};

struct TooltipProperties {
  std::string text;
  std::string supporting_text;

  bool operator==(const TooltipProperties&) const = default;
};

struct BadgeProperties {
  std::string description;
  std::string label;

  bool operator==(const BadgeProperties&) const = default;
};

struct PickerProperties {
  std::string binding;
  std::string minimum;
  std::string maximum;
  std::string today;
  std::string calendar;
  std::optional<unsigned> first_weekday;
  unsigned hour_cycle = 24;
  std::string mode;
  std::string am_label;
  std::string pm_label;
  std::string dial_label;
  std::string input_label;

  bool operator==(const PickerProperties&) const = default;
};

struct RichSpan {
  std::string id;
  std::string text;
  std::string style{};
  std::string action{};

  bool operator==(const RichSpan&) const = default;
};

struct TableColumn {
  std::string field;
  std::string header;
  unsigned width_weight = 1;
  std::string sample{};

  bool operator==(const TableColumn&) const = default;
};

struct TableProperties {
  std::string collection;
  std::vector<TableColumn> columns;
  std::string key_type = "text";

  bool operator==(const TableProperties&) const = default;
};

struct RepeatProperties {
  std::string collection;
  std::string key_type = "text";

  bool operator==(const RepeatProperties&) const = default;
};

struct Node {
  NodeId id = 0;
  Kind kind = Kind::label;
  std::string label;
  std::string value;
  std::string action;
  bool checked = false;
  NodeId parent = 0;
  unsigned spacing = 12;
  unsigned padding = 12;
  unsigned columns = 3;
  unsigned minimum_width = 160;
  unsigned breakpoint = 600;
  NumericProperties numeric{};
  std::string required_message{};
  unsigned visible_lines = 3;
  unsigned max_bytes = maximum_value_bytes;
  std::string placeholder{};
  SelectionProperties selection{};
  std::string appearance{};
  unsigned flex = 0;
  unsigned viewport_width = 0;
  unsigned viewport_height = 0;
  unsigned content_width = 0;
  unsigned content_height = 0;
  unsigned row_spacing = 12;
  std::string horizontal_alignment{};
  std::string vertical_alignment{};
  std::string compact_axis{};
  std::string expanded_axis{};
  std::string split_axis{};
  std::string toolbar_last_item{};
  unsigned first_percent = 50;
  unsigned first_minimum = 0;
  unsigned second_minimum = 0;
  unsigned divider_size = 8;
  NodeId initial_page = 0;
  std::string page_key{};
  std::string page_transition{};
  NodeId header_action = 0;
  bool expanded = false;
  bool disabled = false;
  unsigned progress_percent = 0;
  bool indeterminate = false;
  std::string progress_key{};
  TooltipProperties tooltip{};
  BadgeProperties badge{};
  std::string icon{};
  std::string secondary_action{};
  std::string form_description{};
  unsigned form_spacing = 8;
  std::string previous_label{};
  std::string next_label{};
  unsigned page_count = 0;
  unsigned page_index = 0;
  bool hide_selection_indicator = false;
  PickerProperties picker{};
  std::vector<RichSpan> spans{};
  std::string image_resource{};
  unsigned image_width = 0;
  unsigned image_height = 0;
  unsigned icon_size = 24;
  bool decorative = false;
  TableProperties table{};
  RepeatProperties repeat{};
  std::string model_field{};
  SlotPreview slot_preview = SlotPreview::empty;
  std::string slot_sample{};

  bool operator==(const Node&) const = default;
};

struct IntegerProperty {
  std::string_view key;
  unsigned Node::*value;
  unsigned minimum;
  unsigned maximum;
  std::bitset<128> kinds;
  bool omit_zero = false;
};

constexpr std::bitset<128> kind_mask(Kind kind) {
  return std::bitset<128>{1} << static_cast<unsigned>(kind);
}

inline constexpr unsigned maximum_flex_weight = 100;
inline constexpr auto flex_kinds = kind_mask(Kind::row) | kind_mask(Kind::column) |
    kind_mask(Kind::padding) | kind_mask(Kind::label) | kind_mask(Kind::button) |
    kind_mask(Kind::card) | kind_mask(Kind::callout) | kind_mask(Kind::grid) |
    kind_mask(Kind::wrap) | kind_mask(Kind::adaptive_box) | kind_mask(Kind::alignment) |
    kind_mask(Kind::centered_row) | kind_mask(Kind::overlay) | kind_mask(Kind::toolbar) |
    kind_mask(Kind::split_pane) | kind_mask(Kind::tabs) | kind_mask(Kind::view_switcher) |
    kind_mask(Kind::disclosure) | kind_mask(Kind::radio_group) | kind_mask(Kind::list_box) |
    kind_mask(Kind::button_group) | kind_mask(Kind::code_block) | kind_mask(Kind::progress_indicator) |
    kind_mask(Kind::icon_button) | kind_mask(Kind::toggle_icon_button) | kind_mask(Kind::fab) |
    kind_mask(Kind::extended_fab) | kind_mask(Kind::split_button) | kind_mask(Kind::form_field) |
    kind_mask(Kind::pagination) | kind_mask(Kind::carousel) | kind_mask(Kind::assist_chip) |
    kind_mask(Kind::filter_chip) | kind_mask(Kind::suggestion_chip) | kind_mask(Kind::input_chip) |
    kind_mask(Kind::date_picker) | kind_mask(Kind::time_picker) |
    kind_mask(Kind::link) | kind_mask(Kind::rich_text) |
    kind_mask(Kind::image) | kind_mask(Kind::icon) |
    kind_mask(Kind::list) | kind_mask(Kind::list_item) | kind_mask(Kind::table) |
    kind_mask(Kind::repeat) | kind_mask(Kind::row_selection) |
    kind_mask(Kind::app_bar) | kind_mask(Kind::menu_button);

inline constexpr std::array integer_properties{
    IntegerProperty{"spacing", &Node::spacing, 0, 256,
        kind_mask(Kind::row) | kind_mask(Kind::column) | kind_mask(Kind::adaptive_grid) |
        kind_mask(Kind::grid) | kind_mask(Kind::wrap) | kind_mask(Kind::adaptive_box) |
        kind_mask(Kind::centered_row) | kind_mask(Kind::radio_group) | kind_mask(Kind::list_box) | kind_mask(Kind::repeat)},
    IntegerProperty{"spacing", &Node::form_spacing, 0, 64, kind_mask(Kind::form_field)},
    IntegerProperty{"padding", &Node::padding, 0, 256, kind_mask(Kind::padding)},
    IntegerProperty{"columns", &Node::columns, 1, 12, kind_mask(Kind::adaptive_grid) | kind_mask(Kind::grid)},
    IntegerProperty{"minimum_width", &Node::minimum_width, 80, 4096, kind_mask(Kind::adaptive_grid)},
    IntegerProperty{"breakpoint", &Node::breakpoint, 240, 3840,
        kind_mask(Kind::responsive) | kind_mask(Kind::adaptive_box)},
    IntegerProperty{"visible_lines", &Node::visible_lines, 1, 100,
        kind_mask(Kind::text_area) | kind_mask(Kind::code_block)},
    IntegerProperty{"max_bytes", &Node::max_bytes, 1, maximum_value_bytes,
        kind_mask(Kind::text_area) | kind_mask(Kind::search_field) | kind_mask(Kind::password_field)},
    IntegerProperty{"flex", &Node::flex, 0, maximum_flex_weight, flex_kinds, true},
    IntegerProperty{"viewport_width", &Node::viewport_width, 0, maximum_scroll_extent,
        kind_mask(Kind::scroll) | kind_mask(Kind::horizontal_scroll) | kind_mask(Kind::scroll_area) |
        kind_mask(Kind::code_block), true},
    IntegerProperty{"viewport_height", &Node::viewport_height, 0, maximum_scroll_extent,
        kind_mask(Kind::scroll) | kind_mask(Kind::scroll_area), true},
    IntegerProperty{"content_width", &Node::content_width, 0, maximum_scroll_extent,
        kind_mask(Kind::scroll_area), true},
    IntegerProperty{"content_height", &Node::content_height, 0, maximum_scroll_extent,
        kind_mask(Kind::scroll_area), true},
    IntegerProperty{"row_spacing", &Node::row_spacing, 0, 256, kind_mask(Kind::grid) | kind_mask(Kind::wrap)},
    IntegerProperty{"first_percent", &Node::first_percent, 0, 100, kind_mask(Kind::split_pane)},
    IntegerProperty{"first_minimum", &Node::first_minimum, 0, 4096, kind_mask(Kind::split_pane)},
    IntegerProperty{"second_minimum", &Node::second_minimum, 0, 4096, kind_mask(Kind::split_pane)},
    IntegerProperty{"divider_size", &Node::divider_size, 1, 64, kind_mask(Kind::split_pane)},
    IntegerProperty{"percent", &Node::progress_percent, 0, 100, kind_mask(Kind::progress_indicator)},
    IntegerProperty{"page_count", &Node::page_count, 0, UINT32_MAX, kind_mask(Kind::pagination)},
    IntegerProperty{"page_index", &Node::page_index, 0, UINT32_MAX, kind_mask(Kind::pagination)},
    IntegerProperty{"width", &Node::image_width, 1, maximum_scroll_extent, kind_mask(Kind::image)},
    IntegerProperty{"height", &Node::image_height, 1, maximum_scroll_extent, kind_mask(Kind::image)},
    IntegerProperty{"size", &Node::icon_size, 1, maximum_scroll_extent, kind_mask(Kind::icon)},
};

bool integer_property_applies(const IntegerProperty& property, Kind kind);
bool valid_table(const TableProperties& table);

struct Document {
  std::vector<Node> nodes;
  NodeId next_id = 1;
  unsigned root_spacing = 12;

  bool operator==(const Document&) const = default;
};

std::string_view kind_name(Kind kind);
bool is_layout(Kind kind);
bool is_scroll_area(Kind kind);
bool has_layout_name(Kind kind);
bool is_numeric(Kind kind);
bool is_boolean(Kind kind);
bool is_chip(Kind kind);
bool is_action_button(Kind kind);
constexpr bool is_media(Kind kind) { return kind == Kind::image || kind == Kind::icon; }
bool has_primary_action(Kind kind);
bool supports_icon(Kind kind);
constexpr bool is_menu_container(Kind kind) { return kind == Kind::menu_button || kind == Kind::submenu; }
constexpr bool is_menu_entry(Kind kind) {
  return kind == Kind::menu_item || kind == Kind::menu_separator || kind == Kind::submenu;
}
constexpr bool is_bar_action(Kind kind) { return kind == Kind::app_bar_action || kind == Kind::menu_button; }
bool supports_disabled(const Document& document, const Node& node);
bool menu_has_commands(const Document& document, NodeId menu);
std::size_t menu_level(const Document& document, const Node& node);
bool supports_tooltip(Kind kind);
bool supports_badge(Kind kind);
bool valid_tooltip(const TooltipProperties& tooltip);
bool valid_badge(const BadgeProperties& badge);
bool is_field_variant(Kind kind);
bool has_placeholder(Kind kind);
bool has_selection_options(Kind kind);
bool supports_option_icons(Kind kind);
bool valid_project_id(std::string_view value);
bool valid_selection(Kind kind, const SelectionProperties& selection);
std::string_view selection_option_name(Kind kind);
bool valid_numeric(const NumericProperties& range);
bool valid_numeric_key(std::string_view key);
std::string numeric_binding(const Node& node);
std::size_t child_limit(Kind kind);
bool accepts_child(Kind parent, Kind child);
bool has_authored_pages(Kind kind);
bool is_paged_widget(Kind kind);
constexpr bool is_date_time_picker(Kind kind) {
  return kind == Kind::date_picker || kind == Kind::time_picker;
}
bool has_page_binding(Kind kind);
std::size_t initial_page_index(const Document& document, const Node& layout);
std::string page_binding(const Node& node);
std::string progress_binding(const Node& node);
std::string picker_binding(const Node& node);
const Node* find_node(const Document& document, NodeId id);
const Node* containing_repeat(const Document& document, const Node& node);
bool supports_model_field(Kind kind);
bool supports_repeat_content(Kind kind);
using CollectionFields = std::map<std::string, std::string, std::less<>>;
std::optional<CollectionFields> repeat_fields(const Document& document, NodeId repeat_id);
bool rename_node(Document& document, NodeId id, std::string_view label);
std::vector<const Node*> children_of(const Document& document, NodeId parent);
bool move_node(Document& document, NodeId id, NodeId parent, NodeId before);
std::map<NodeId, NodeId> duplicate_subtree(Document& document, NodeId id);
std::optional<NodeId> wrap_in_column(Document& document, NodeId id, std::string label);
void remove_subtree(Document& document, NodeId id);
std::string binding_id(NodeId id);
std::string slot_id(NodeId id);
bool valid_label(std::string_view label);
bool valid_form_description(std::string_view text);
bool valid_paragraph_text(std::string_view text);
bool valid_action_id(std::string_view action);
bool valid_document(const Document& document);

struct DesignReadIssue {
  NodeId node = 0;
  std::string field;
  std::optional<std::string> unsupported_kind;
  std::string view;
};

std::optional<Document> decode_document(std::string_view bytes, DesignReadIssue* issue = nullptr);
std::optional<std::string> encode_document(const Document& document);

class History {
 public:
  const Document& document() const { return document_; }
  bool can_undo() const { return !undo_.empty(); }
  bool can_redo() const { return !redo_.empty(); }

  void reset(Document document);
  bool commit(Document document);
  bool undo();
  bool redo();

 private:
  bool restore(std::vector<Document>& from, std::vector<Document>& to);

  Document document_;
  std::vector<Document> undo_;
  std::vector<Document> redo_;
};

}  // namespace plainroot::designer
