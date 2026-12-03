#include "view_export.hpp"
#include "repeat_export.hpp"

#include "application_design.hpp"
#include "component_appearance.hpp"
#include "layout_choices.hpp"
#include "picker_properties.hpp"
#include "rich_text_properties.hpp"

#include <algorithm>
#include <charconv>
#include <map>
#include <set>
#include <sstream>

namespace plainroot::designer {
namespace {

static_assert(maximum_nodes == 32, "Keep the generated host's binding capacity in sync with the document limit");

class SourceOutput : public std::ostringstream {
 public:
  explicit SourceOutput(std::vector<NodeSourceRange>* ranges = nullptr) : ranges(ranges) {}

  std::size_t offset() { return static_cast<std::size_t>(tellp()); }

  std::vector<NodeSourceRange>* const ranges;
};

class NodeRange {
 public:
  NodeRange(SourceOutput& output, NodeId node) : output_(output) {
    if (!output_.ranges) return;
    index_ = output_.ranges->size();
    output_.ranges->push_back({node, output_.offset(), 0});
  }
  ~NodeRange() {
    if (output_.ranges) (*output_.ranges)[index_].end = output_.offset();
  }
  NodeRange(const NodeRange&) = delete;
  NodeRange& operator=(const NodeRange&) = delete;

 private:
  SourceOutput& output_;
  std::size_t index_ = 0;
};

void trim_source_ranges(std::string_view source, std::vector<NodeSourceRange>& ranges) {
  constexpr std::string_view whitespace = " \t\n\r";
  for (auto& range : ranges) {
    const auto emitted = source.substr(range.begin, range.end - range.begin);
    const auto first = emitted.find_first_not_of(whitespace);
    if (first == std::string_view::npos) {
      range.end = range.begin;
      continue;
    }
    range.end = range.begin + emitted.find_last_not_of(whitespace) + 1;
    range.begin += first;
  }
  std::erase_if(ranges, [](const auto& range) { return range.begin == range.end; });
}

// These escapes have the same meaning in the C++ and Lua string subsets.
std::string literal(std::string_view value) {
  std::string result = "\"";
  for (const char byte : value) {
    switch (byte) {
      case '\\': result += "\\\\"; break;
      case '"': result += "\\\""; break;
      case '\n': result += "\\n"; break;
      case '\t': result += "\\t"; break;
      default: result += byte; break;
    }
  }
  return result + '"';
}

std::string message_context(NodeId id) {
  return "Designer widget " + std::to_string(id);
}

std::string paragraph_context(NodeId id) {
  return "Designer paragraph " + std::to_string(id);
}

std::string span_context(NodeId id) {
  return "Designer span " + std::to_string(id);
}

std::string placeholder_context(NodeId id) {
  return "Designer placeholder " + std::to_string(id);
}

std::string option_context(NodeId id, std::int32_t value) {
  return "Designer option " + std::to_string(id) + ":" + std::to_string(value);
}

std::string attachment_context(NodeId id, std::string_view property) {
  return "Designer " + std::string(property) + " " + std::to_string(id);
}

bool has_attachments(const Node& node) {
  return !node.tooltip.text.empty() || !node.badge.description.empty();
}

bool needs_copy_translate(const Node& node) {
  return node.kind == Kind::form_field || node.kind == Kind::time_picker || node.kind == Kind::table ||
      node.kind == Kind::rich_text || node.kind == Kind::app_bar || is_paged_widget(node.kind) || has_attachments(node);
}

std::string icon_constant(std::string_view name) {
  if (name.empty()) return "0";
  std::string result = "PLAINROOT_UI_ICON_";
  for (char byte : name)
    result += byte >= 'a' && byte <= 'z' ? static_cast<char>(byte - 'a' + 'A') : byte;
  return result;
}

std::string localized_lua(std::string_view message, std::string_view context) {
  return "{ message = " + literal(message) + ", context = " + literal(context) + " }";
}

std::string number_literal(double value) {
  std::array<char, 64> output{};
  const auto text = std::to_chars(output.data(), output.data() + output.size(), value);
  return {output.data(), text.ptr};
}

constexpr std::string_view cpp_header_start = R"cpp(#include <plainroot/ui/widgets.h>
#include <array>
#include <cstdint>
#include <string_view>

#ifndef PLAINROOT_GENERATED_VIEW_NAMESPACE
#define PLAINROOT_GENERATED_VIEW_NAMESPACE plainroot_generated_view
#define PLAINROOT_GENERATED_VIEW_DEFAULT_NAMESPACE
#endif

namespace PLAINROOT_GENERATED_VIEW_NAMESPACE {

// The host and its callback data must outlive the widget subtree.
// Use one Host per mounted view. The generated view owns its individual widgets.
struct Host {
  void* data = nullptr;
  std::string_view (*translate)(void*, std::string_view, std::string_view) = nullptr;
  void (*action)(void*, std::string_view) = nullptr;
  void (*text_changed)(void*, std::string_view, std::string_view) = nullptr;
  void (*toggle_changed)(void*, std::string_view, bool) = nullptr;
  void (*slot)(void*, std::string_view, plainroot_ui_widget*) = nullptr;
  void (*number_changed)(void*, std::string_view, double) = nullptr;

  struct Number {
    plainroot_ui_widget* widget = nullptr;
    std::string_view binding;
    bool slider = false;
  };
  struct RequiredField {
    plainroot_ui_widget* input = nullptr;
    plainroot_ui_widget* field = nullptr;
    std::string_view message;
    std::string_view context;
  };
  std::array<Number, 32> numbers{};
  std::array<RequiredField, 32> required_fields{};
  std::size_t number_count = 0;
  std::size_t field_count = 0;
  bool syncing_numbers = false;
  bool validation_started = false;
)cpp";

constexpr std::string_view cpp_page_fields = R"cpp(
  struct PageBinding {
    plainroot_ui_widget* widget = nullptr;
    std::string_view name;
    bool crossfade = false;
  };
  std::array<PageBinding, 32> page_bindings{};
  std::size_t page_count = 0;
)cpp";

constexpr std::string_view cpp_progress_fields = R"cpp(
  struct ProgressBinding {
    plainroot_ui_widget* widget = nullptr;
    std::string_view name;
  };
  std::array<ProgressBinding, 32> progress_indicators{};
  std::size_t progress_count = 0;
)cpp";

constexpr std::string_view cpp_progress_api = R"cpp(// The indicator is borrowed until the view is removed or replaced.
inline plainroot_ui_widget* progress_indicator(const Host& host, std::string_view binding) {
  for (std::size_t i = 0; i < host.progress_count; ++i)
    if (host.progress_indicators[i].name == binding) return host.progress_indicators[i].widget;
  return nullptr;
}

)cpp";

constexpr std::string_view cpp_paged_fields = R"cpp(
  struct PagedBinding {
    plainroot_ui_widget* widget = nullptr;
    std::string_view name;
  };
  std::array<PagedBinding, 32> paged_widgets{};
  std::size_t paged_count = 0;
)cpp";

constexpr std::string_view cpp_paged_api = R"cpp(// The widget is borrowed until the view is removed or replaced.
inline plainroot_ui_widget* paged_widget(const Host& host, std::string_view binding) {
  for (std::size_t i = 0; i < host.paged_count; ++i)
    if (host.paged_widgets[i].name == binding) return host.paged_widgets[i].widget;
  return nullptr;
}

)cpp";

constexpr std::string_view cpp_picker_fields = R"cpp(
  struct PickerBinding {
    plainroot_ui_widget* widget = nullptr;
    std::string_view name;
  };
  std::array<PickerBinding, 32> date_time_pickers{};
  std::size_t picker_count = 0;
)cpp";

constexpr std::string_view cpp_picker_api = R"cpp(// Reacquire the widget when the view is rebuilt.
inline plainroot_ui_widget* date_time_picker(const Host& host, std::string_view binding) {
  for (std::size_t i = 0; i < host.picker_count; ++i)
    if (host.date_time_pickers[i].name == binding) return host.date_time_pickers[i].widget;
  return nullptr;
}

)cpp";

constexpr std::string_view cpp_image_fields = R"cpp(
  struct ImageBinding {
    plainroot_ui_widget* widget = nullptr;
    std::string_view resource;
  };
  std::array<ImageBinding, 32> images{};
  std::size_t image_count = 0;
)cpp";

constexpr std::string_view cpp_image_api = R"cpp(// The host owns each image through the last submitted frame that uses it.
inline bool set_image_resource(const Host& host, std::string_view resource,
    plainroot_render_image_id id, std::uint32_t width, std::uint32_t height) {
  if (resource.empty() || width == 0 || height == 0) return false;
  bool found = false;
  for (std::size_t index = 0; index < host.image_count; ++index) {
    const auto& image = host.images[index];
    if (image.resource != resource) continue;
    if (plainroot_ui_image_set_resource_v1(image.widget, id, width, height) != PLAINROOT_UI_RESULT_OK)
      return false;
    found = true;
  }
  return found;
}

)cpp";

constexpr std::string_view cpp_table_fields = R"cpp(
  struct TableBinding {
    plainroot_ui_widget* widget = nullptr;
    std::string_view id;
    std::string_view collection;
    std::uint32_t key_type = 0;
    const plainroot_toolkit_model_field_definition_v1* fields = nullptr;
    std::uint32_t column_count = 0;
  };
  std::array<TableBinding, 32> tables{};
  std::size_t table_count = 0;
)cpp";

constexpr std::string_view cpp_table_api = R"cpp(// Supply a current snapshot after mounting the view, and on model changes.
inline plainroot_toolkit_result_v1 set_table_collection(const Host& host, std::string_view table_id,
    const plainroot_toolkit_model_collection_v1& snapshot, char* error = nullptr, std::size_t error_size = 0) {
  for (std::size_t index = 0; index < host.table_count; ++index) {
    const auto& table = host.tables[index];
    if (table.id != table_id) continue;
    if (snapshot.struct_size < sizeof(snapshot) || snapshot.key_type != table.key_type ||
        !snapshot.name_utf8 || snapshot.name_length != table.collection.size() ||
        std::string_view(snapshot.name_utf8, snapshot.name_length) != table.collection)
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    return plainroot_toolkit_model_table_set_collection_v1(
        table.widget, &snapshot, table.fields, table.column_count, error, error_size);
  }
  return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
}

)cpp";

constexpr std::string_view cpp_header_end = R"cpp(};

inline std::uint32_t length(std::string_view text) {
  return static_cast<std::uint32_t>(text.size());
}

inline void number_changed(void* data, plainroot_ui_widget* widget) {
  auto& host = *static_cast<Host*>(data);
  if (host.syncing_numbers) return;
  for (std::size_t index = 0; index < host.number_count; ++index) {
    const auto& source = host.numbers[index];
    if (source.widget != widget) continue;
    double value = 0;
    const auto get = source.slider ? plainroot_ui_slider_get_value_v1 : plainroot_ui_number_stepper_get_value_v1;
    if (get(widget, &value) != PLAINROOT_UI_RESULT_OK) return;
    host.syncing_numbers = true;
    for (std::size_t peer_index = 0; peer_index < host.number_count; ++peer_index) {
      const auto& peer = host.numbers[peer_index];
      if (peer.widget == widget || peer.binding != source.binding) continue;
      const auto set = peer.slider ? plainroot_ui_slider_set_value_v1 : plainroot_ui_number_stepper_set_value_v1;
      (void)set(peer.widget, value);
    }
    host.syncing_numbers = false;
    if (host.number_changed) host.number_changed(host.data, source.binding, value);
    return;
  }
}

inline bool validate(Host& host) {
  host.validation_started = true;
  bool accepted = true;
  for (std::size_t index = 0; index < host.field_count; ++index) {
    const auto& field = host.required_fields[index];
    const char* value = nullptr;
    std::uint32_t size = 0;
    const bool present = plainroot_ui_text_field_get_text_v1(field.input, &value, &size) ==
        PLAINROOT_UI_RESULT_OK && size != 0;
    const auto message = present ? std::string_view{} :
        (host.translate ? host.translate(host.data, field.message, field.context) : field.message);
    if (plainroot_ui_form_field_set_error_v1(field.field, message.empty() ? "" : message.data(),
          length(message)) != PLAINROOT_UI_RESULT_OK || !present) accepted = false;
  }
  return accepted;
}

)cpp";

constexpr std::string_view cpp_page_api = R"cpp(inline plainroot_ui_result_v1 active_page(
    const Host& host, std::string_view binding, std::uint32_t* index) {
  for (std::size_t i = 0; i < host.page_count; ++i) {
    const auto& page = host.page_bindings[i];
    if (page.name == binding)
      return plainroot_ui_view_switcher_get_active_v1(page.widget, index);
  }
  return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
}

inline plainroot_ui_result_v1 select_page(
    Host& host, std::string_view binding, std::uint32_t index) {
  for (std::size_t i = 0; i < host.page_count; ++i) {
    const auto& page = host.page_bindings[i];
    if (page.name != binding) continue;
    if (!page.crossfade) return plainroot_ui_view_switcher_set_active_v1(page.widget, index);
    const plainroot_ui_transition_options_v1 motion{sizeof(motion),
        PLAINROOT_UI_TRANSITION_CROSSFADE, PLAINROOT_UI_TRANSITION_AXIS_NONE,
        PLAINROOT_UI_TRANSITION_FORWARD, 1, PLAINROOT_UI_TRANSITION_EASING_STANDARD, 0.2F};
    return plainroot_ui_view_switcher_set_active_transition_v1(page.widget, index, &motion);
  }
  return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
}

)cpp";

bool needs_content_header(const Document& document) {
  return std::ranges::any_of(document.nodes, [](const Node& node) {
    return node.kind == Kind::paragraph || node.kind == Kind::callout || node.kind == Kind::divider ||
        node.kind == Kind::link || node.kind == Kind::rich_text ||
        node.kind == Kind::disclosure || node.kind == Kind::code_block;
  });
}

bool has_page_bindings(const Document& document) {
  return std::ranges::any_of(document.nodes, [](const Node& node) { return node.kind == Kind::view_switcher; });
}

bool has_progress_indicators(const Document& document) {
  return std::ranges::any_of(document.nodes, [](const Node& node) { return node.kind == Kind::progress_indicator; });
}

bool has_paged_widgets(const Document& document) {
  return std::ranges::any_of(document.nodes, [](const Node& node) { return is_paged_widget(node.kind); });
}

bool has_date_time_pickers(const Document& document) {
  return std::ranges::any_of(document.nodes, [](const Node& node) { return is_date_time_picker(node.kind); });
}

bool has_images(const Document& document) {
  return std::ranges::any_of(document.nodes, [](const Node& node) { return node.kind == Kind::image; });
}

bool has_tables(const Document& document) {
  return std::ranges::any_of(document.nodes, [](const Node& node) { return node.kind == Kind::table; });
}

bool has_repeats(const Document& document) {
  return std::ranges::any_of(document.nodes, [](const Node& node) { return node.kind == Kind::repeat; });
}

bool has_app_bar(const Document& document) {
  return std::ranges::any_of(document.nodes, [](const Node& node) { return node.kind == Kind::app_bar; });
}

bool has_menu(const Document& document) {
  return std::ranges::any_of(document.nodes, [](const Node& node) { return node.kind == Kind::menu_button; });
}

void write_cpp_header(std::ostringstream& output, bool content, bool page_bindings,
                      bool progress_indicators, bool copies_translations, bool paged_widgets,
                      bool date_time_pickers, bool images, bool tables, bool repeats, bool app_bar, bool menu) {
  output << "// Generated by Plainroot Designer. Edit the design document to regenerate.\n"
         << "#pragma once\n\n";
  if (content) output << "#include <plainroot/ui/content.h>\n";
  if (app_bar) output << "#include <plainroot/toolkit/toolkit.h>\n";
  if (menu) output << "#include <plainroot/ui/style.h>\n";
  if (tables || repeats) output << "#include <plainroot/toolkit/model.h>\n";
  if (repeats) output << "#include <memory>\n#include <new>\n#include <utility>\n";
  else if (app_bar) output << "#include <memory>\n";
  if (page_bindings) output << "#include <plainroot/ui/motion.h>\n";
  if (copies_translations || repeats) output << "#include <string>\n";
  output << cpp_header_start;
  if (page_bindings) output << cpp_page_fields;
  if (progress_indicators) output << cpp_progress_fields;
  if (paged_widgets) output << cpp_paged_fields;
  if (date_time_pickers) output << cpp_picker_fields;
  if (images) output << cpp_image_fields;
  if (tables) output << cpp_table_fields;
  if (repeats) output << cpp_repeat_fields;
  output << cpp_header_end;
  if (page_bindings) output << cpp_page_api;
  if (progress_indicators) output << cpp_progress_api;
  if (paged_widgets) output << cpp_paged_api;
  if (date_time_pickers) output << cpp_picker_api;
  if (images) output << cpp_image_api;
  if (tables) output << cpp_table_api;
  if (repeats) output << cpp_repeat_api;
}

constexpr std::string_view cpp_helpers = R"cpp(
  if (!root) return nullptr;
  host.number_count = 0;
  host.field_count = 0;
  host.validation_started = false;
  host.syncing_numbers = false;
)cpp";

constexpr std::string_view cpp_append = R"cpp(  [[maybe_unused]] const auto append = [root, &host](plainroot_ui_widget* child,
                                             plainroot_ui_widget* parent = nullptr) {
    if (child && plainroot_ui_widget_add_child_v1(parent ? parent : root, child) == PLAINROOT_UI_RESULT_OK)
      return true;
)cpp";

constexpr std::string_view cpp_carousel_append = R"cpp(  const auto attach_child = [](plainroot_ui_widget* parent,
                                                                plainroot_ui_widget* child) {
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    if (plainroot_ui_widget_accessibility_v1(parent, &info) == PLAINROOT_UI_RESULT_OK &&
        info.role == PLAINROOT_UI_WIDGET_CAROUSEL)
      return plainroot_ui_carousel_add_slide_v1(parent, child);
    return plainroot_ui_widget_add_child_v1(parent, child);
  };
  [[maybe_unused]] const auto append = [root, &host, &attach_child](plainroot_ui_widget* child,
                                                                    plainroot_ui_widget* parent = nullptr) {
    if (child && attach_child(parent ? parent : root, child) == PLAINROOT_UI_RESULT_OK)
      return true;
)cpp";

constexpr std::string_view cpp_append_cleanup = R"cpp(    if (child) plainroot_ui_widget_destroy_subtree_v1(child);
    plainroot_ui_widget_destroy_subtree_v1(root);
    host.number_count = 0;
    host.field_count = 0;
    return false;
  };
  [[maybe_unused]] const auto translate = [&host](std::string_view text, std::string_view context) {
    return host.translate ? host.translate(host.data, text, context) : text;
  };
)cpp";

void write_cpp_appearance(std::ostringstream& output, std::string_view setter,
                          const AppearanceOption& option) {
  output << "    if (" << setter << "(widget, " << option.cpp_constant << ") != PLAINROOT_UI_RESULT_OK) {\n"
         << "      (void)append(nullptr);\n"
         << "      return nullptr;\n"
         << "    }\n";
}

void write_cpp_attachments(std::ostringstream& output, const Node& node, bool in_repeat = false) {
  const auto text = [&](std::string_view variable, std::string_view value, std::string_view property) {
    output << "    const auto " << variable << " = copy_translate(" << literal(value)
           << ", " << literal(attachment_context(node.id, property)) << ");\n";
  };
  const auto check = [&](std::string_view call) {
    output << "    if (" << call << " != PLAINROOT_UI_RESULT_OK) {\n"
           << (in_repeat ? "      append(nullptr);\n" : "      (void)plainroot_ui_widget_destroy_subtree_v1(root);\n")
           << "      return nullptr;\n"
           << "    }\n";
  };
  if (!node.tooltip.text.empty()) {
    text("tooltip", node.tooltip.text, "tooltip");
    if (node.tooltip.supporting_text.empty()) {
      check("plainroot_ui_widget_set_tooltip_v1(widget, tooltip.data(), length(tooltip))");
    } else {
      text("details", node.tooltip.supporting_text, "tooltip details");
      check("plainroot_ui_widget_set_rich_tooltip_v1(widget, tooltip.data(), length(tooltip), details.data(), length(details))");
    }
  }
  if (!node.badge.description.empty()) {
    text("badge_description", node.badge.description, "badge description");
    if (node.badge.label.empty()) {
      check("plainroot_ui_widget_set_badge_v1(widget, PLAINROOT_UI_BADGE_DOT, nullptr, 0, badge_description.data(), length(badge_description))");
    } else {
      text("badge_label", node.badge.label, "badge label");
      check("plainroot_ui_widget_set_badge_v1(widget, PLAINROOT_UI_BADGE_LABEL, badge_label.data(), length(badge_label), badge_description.data(), length(badge_description))");
    }
  }
}

void write_cpp_node(SourceOutput& output, const Document& document, const Node& node,
                    std::string_view parent, bool header_action = false, const Node* form = nullptr,
                    bool in_repeat = false);

void write_cpp_date(std::ostringstream& output, std::string_view value) {
  if (const auto date = parse_civil_date(value))
    output << "{sizeof(plainroot_core_civil_date_v1), " << date->year << ", "
           << date->month << ", " << date->day << "}";
  else
    output << "{}";
}

void write_cpp_time(std::ostringstream& output, std::string_view value) {
  const auto time = *parse_wall_time(value);
  output << "{sizeof(plainroot_core_time_of_day_v1), " << time.hour << ", " << time.minute << ", 0, 0}";
}

void write_cpp_picker(std::ostringstream& output, const Node& node, std::string_view parent) {
  const auto& picker = node.picker;
  const bool date = node.kind == Kind::date_picker;
  const auto caption = date ? "translate" : "copy_translate";
  output << "    const auto label = " << caption << "(" << literal(node.label) << ", "
         << literal(message_context(node.id)) << ");\n";
  if (date) {
    output << "    const plainroot_ui_date_picker_options_v1 options{sizeof(options),\n"
           << "        1, ";
    write_cpp_date(output, node.value);
    for (const auto& value : {&picker.today, &picker.minimum, &picker.maximum}) {
      output << ",\n        " << (value->empty() ? 0 : 1) << ", ";
      write_cpp_date(output, *value);
    }
    output << ",\n        0, 0, ";
    if (picker.first_weekday) output << *picker.first_weekday;
    else output << "PLAINROOT_UI_DATE_PICKER_FIRST_WEEKDAY_LOCALE";
    output << ", nullptr, 0, nullptr, 0, {label.data(), length(label)}, nullptr, nullptr};\n";
  } else {
    for (const auto& property : time_picker_labels)
      if (const auto& text = picker.*property.value; !text.empty())
        output << "    const auto " << property.key << " = copy_translate(" << literal(text)
               << ", " << literal(attachment_context(node.id, property.key)) << ");\n";
    for (const auto& property : picker_range_properties)
      if (const auto& text = picker.*property.value; !text.empty()) {
        output << "    const plainroot_core_time_of_day_v1 " << property.key;
        write_cpp_time(output, text);
        output << ";\n";
      }
    output << "    const plainroot_ui_time_picker_options_v1 options{sizeof(options),\n        ";
    write_cpp_time(output, node.value);
    output << ", " << (picker.hour_cycle == 24 ? 1 : 0) << ", "
           << (picker.mode == "input" ? "PLAINROOT_UI_TIME_PICKER_INPUT" : "PLAINROOT_UI_TIME_PICKER_DIAL");
    for (const auto& property : time_picker_labels) {
      output << ",\n        ";
      if ((picker.*property.value).empty()) output << "{}";
      else output << "{" << property.key << ".data(), length(" << property.key << ")}";
    }
    output << ",\n        {label.data(), length(label)}, nullptr, nullptr};\n";
  }
  output << "    auto* widget = plainroot_ui_" << kind_name(node.kind)
         << "_create_v1(context, &options, " << node.flex << ".0F);\n"
         << "    if (!append(widget, " << parent << ")) return nullptr;\n";
  if (date && calendar_id(picker.calendar) != PLAINROOT_UI_CALENDAR_GREGORIAN) {
    output << "    if (plainroot_ui_date_picker_set_calendar_system_v1(widget, "
           << calendar_constant(picker.calendar) << ") != PLAINROOT_UI_RESULT_OK) {\n"
           << "      append(nullptr);\n      return nullptr;\n    }\n";
  }
  if (!date && (!picker.minimum.empty() || !picker.maximum.empty())) {
    output << "    if (plainroot_ui_time_picker_set_bounds_v1(widget, "
           << (picker.minimum.empty() ? "nullptr" : "&minimum") << ", "
           << (picker.maximum.empty() ? "nullptr" : "&maximum") << ") != PLAINROOT_UI_RESULT_OK) {\n"
           << "      append(nullptr);\n      return nullptr;\n    }\n";
  }
  output << "    record_picker(widget, " << literal(picker_binding(node)) << ");\n";
}

void write_cpp_paging_labels(std::ostringstream& output, const Node& node) {
  output << "    const auto title = copy_translate(" << literal(node.label) << ", "
         << literal(message_context(node.id)) << ");\n"
         << "    const auto previous = copy_translate(" << literal(node.previous_label) << ", "
         << literal(attachment_context(node.id, "previous button")) << ");\n"
         << "    const auto next = copy_translate(" << literal(node.next_label) << ", "
         << literal(attachment_context(node.id, "next button")) << ");\n";
}

void write_cpp_layout(SourceOutput& output, const Document& document, const Node& node,
                      std::string_view parent, bool in_repeat) {
  const std::string name = "layout_" + std::to_string(node.id);
  if (node.kind == Kind::carousel) {
    write_cpp_paging_labels(output, node);
    output << "    const plainroot_ui_carousel_options_v1 carousel{sizeof(carousel),\n"
           << "        previous.data(), length(previous), next.data(), length(next), title.data(), length(title)};\n";
  } else if (node.kind == Kind::toolbar || node.kind == Kind::split_pane || has_authored_pages(node.kind) ||
             node.kind == Kind::tab_page || node.kind == Kind::disclosure ||
             node.kind == Kind::list || node.kind == Kind::list_item) {
    output << "    const auto layout_name = translate(" << literal(node.label) << ", "
           << literal(message_context(node.id)) << ");\n";
  }
  output << "    auto* " << name << " = ";
  switch (node.kind) {
    case Kind::row:
    case Kind::column:
      output << "plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_"
             << (node.kind == Kind::row ? "HORIZONTAL" : "VERTICAL") << ", "
             << node.spacing << ".0F, " << node.flex << ".0F)";
      break;
    case Kind::padding:
      output << "plainroot_ui_padding_create_v1(context";
      for (unsigned edge = 0; edge < 4; ++edge) output << ", " << node.padding << ".0F";
      output << ", " << node.flex << ".0F)";
      break;
    case Kind::card: {
      const auto* variant = appearance_option(node);
      output << "plainroot_ui_card_create_v1(context, "
             << (variant ? variant->cpp_constant : card_variants.front().cpp_constant)
             << ", " << node.flex << ".0F)";
      break;
    }
    case Kind::callout: {
      const auto* tone = appearance_option(node);
      output << "plainroot_ui_callout_create_v1(context, "
             << (tone ? tone->cpp_constant : callout_tones.front().cpp_constant)
             << ", " << node.flex << ".0F)";
      break;
    }
    case Kind::scroll:
      output << "plainroot_ui_vertical_scroll_area_create_v1(context, "
             << node.viewport_width << ".0F, " << node.viewport_height << ".0F, 1.0F)";
      break;
    case Kind::horizontal_scroll:
      output << "plainroot_ui_horizontal_scroll_area_create_v1(context, "
             << node.viewport_width << ".0F, 0.0F)";
      break;
    case Kind::scroll_area:
      output << "plainroot_ui_scroll_area_create_v1(context, "
             << node.viewport_width << ".0F, " << node.viewport_height << ".0F, 0.0F)";
      break;
    case Kind::adaptive_grid:
      output << "plainroot_ui_adaptive_grid_create_v1(context, " << node.minimum_width
             << ".0F, " << node.columns << ", " << node.spacing << ".0F, " << node.spacing
             << ".0F, 0.0F)";
      break;
    case Kind::grid:
      output << "plainroot_ui_grid_create_v1(context, " << node.columns << ", " << node.spacing
             << ".0F, " << node.row_spacing << ".0F, " << node.flex << ".0F)";
      break;
    case Kind::wrap:
      output << "plainroot_ui_wrap_create_v1(context, " << node.spacing << ".0F, "
             << node.row_spacing << ".0F, " << node.flex << ".0F)";
      break;
    case Kind::adaptive_box:
      output << "plainroot_ui_adaptive_box_create_v1(context, " << compact_axis.selected(node)->cpp_constant
             << ", " << expanded_axis.selected(node)->cpp_constant << ", " << node.breakpoint
             << ".0F, " << node.spacing
             << ".0F, " << node.flex << ".0F)";
      break;
    case Kind::alignment:
      output << "plainroot_ui_alignment_create_v1(context, "
             << horizontal_alignment.selected(node)->cpp_constant << ", "
             << vertical_alignment.selected(node)->cpp_constant << ", " << node.flex << ".0F)";
      break;
    case Kind::centered_row:
      output << "plainroot_ui_centered_row_create_v1(context, " << node.spacing << ".0F, " << node.flex << ".0F)";
      break;
    case Kind::overlay:
      output << "plainroot_ui_overlay_create_v1(context, " << node.flex << ".0F)";
      break;
    case Kind::toolbar:
      output << "plainroot_ui_toolbar_create_v1(context, layout_name.data(), length(layout_name), "
             << node.flex << ".0F)";
      break;
    case Kind::split_pane:
      output << "plainroot_ui_split_pane_create_v1(context, " << split_axis.selected(node)->cpp_constant
             << ", " << number_literal(node.first_percent / 100.0) << ", " << node.first_minimum
             << ".0F, " << node.second_minimum << ".0F, " << node.divider_size << ".0F, " << node.flex << ".0F)";
      break;
    case Kind::tabs:
      output << "plainroot_ui_tabs_create_v1(context, " << node.flex << ".0F)";
      break;
    case Kind::list:
    case Kind::list_item:
      output << "plainroot_ui_" << kind_name(node.kind) << "_create_v1(context, " << node.flex << ".0F)";
      break;
    case Kind::tab_page:
      output << "plainroot_ui_tab_create_v1(context, layout_name.data(), length(layout_name))";
      break;
    case Kind::view_switcher:
      output << "plainroot_ui_view_switcher_create_v1(context, " << node.flex << ".0F)";
      break;
    case Kind::carousel:
      output << "plainroot_ui_carousel_create_v1(context, &carousel, " << node.flex << ".0F)";
      break;
    case Kind::disclosure:
      output << "plainroot_ui_disclosure_create_v1(context, layout_name.data(), length(layout_name), "
             << (node.expanded ? '1' : '0') << ", " << node.flex << ".0F, nullptr, nullptr)";
      break;
    case Kind::responsive:
      output << "plainroot_ui_responsive_view_create_v1(context, 0.0F)";
      break;
    default: return;
  }
  output << ";\n    if (!append(" << name << ", " << parent << ")) return nullptr;\n";
  if (node.kind == Kind::toolbar && toolbar_last_item.selected(node)->value == 1)
    output << "    if (plainroot_ui_toolbar_set_end_slot_v1(" << name
           << ", 1) != PLAINROOT_UI_RESULT_OK) {\n"
           << "      (void)plainroot_ui_widget_destroy_subtree_v1(root);\n      return nullptr;\n    }\n";
  if (node.kind == Kind::split_pane || (has_authored_pages(node.kind) && node.kind != Kind::carousel) ||
      node.kind == Kind::list || node.kind == Kind::list_item)
    output << "    if (plainroot_ui_widget_set_accessible_name_v1(" << name
           << ", layout_name.data(), length(layout_name)) != PLAINROOT_UI_RESULT_OK) {\n"
           << "      (void)plainroot_ui_widget_destroy_subtree_v1(root);\n      return nullptr;\n    }\n";
  if (node.kind == Kind::list_item && !node.appearance.empty())
    output << "    if (plainroot_ui_list_item_set_variant_v1(" << name << ", "
           << appearance_option(node)->cpp_constant << ") != PLAINROOT_UI_RESULT_OK) {\n"
           << "      (void)plainroot_ui_widget_destroy_subtree_v1(root);\n      return nullptr;\n    }\n";
  if (is_scroll_area(node.kind) && node.kind != Kind::scroll) {
    output << "    const auto scroll_name = translate(" << literal(node.label) << ", "
           << literal(message_context(node.id)) << ");\n"
           << "    if (plainroot_ui_scroll_area_set_keyboard_navigation_v1(" << name
           << ", 1) != PLAINROOT_UI_RESULT_OK ||\n"
           << "        plainroot_ui_widget_set_accessible_name_v1(" << name
           << ", scroll_name.data(), length(scroll_name)) != PLAINROOT_UI_RESULT_OK";
    if (node.content_width != 0)
      output << " ||\n        plainroot_ui_scroll_area_set_content_size_v1(" << name << ", "
             << node.content_width << ".0F, " << node.content_height << ".0F) != PLAINROOT_UI_RESULT_OK";
    output << ") {\n      (void)plainroot_ui_widget_destroy_subtree_v1(root);\n"
           << "      return nullptr;\n    }\n";
  }
  const auto children = children_of(document, node.id);
  if (node.kind == Kind::responsive) {
    for (std::size_t index = 0; index < std::max<std::size_t>(children.size(), 1); ++index) {
      const auto slot = name + "_branch_" + std::to_string(index);
      output << "    auto* " << slot
             << " = plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);\n"
             << "    if (!append(" << slot << ", " << name << ")) return nullptr;\n";
      if (!children.empty()) write_cpp_node(output, document, *children[index], slot);
      if (children.size() == 2 && index == 0) {
        output << "    const plainroot_ui_responsive_rule_v1 compact{sizeof(compact), 0, 0, "
               << "PLAINROOT_UI_RESPONSIVE_MAX_WIDTH, 0, " << node.breakpoint << ".0F, 0, 0};\n"
               << "    if (plainroot_ui_responsive_view_add_rule_v1(" << name << ", " << slot
               << ", &compact) != PLAINROOT_UI_RESULT_OK) {\n"
               << "      append(nullptr);\n      return nullptr;\n    }\n";
      } else {
        output << "    if (plainroot_ui_responsive_view_set_default_v1(" << name << ", " << slot
               << ") != PLAINROOT_UI_RESULT_OK) {\n"
               << "      append(nullptr);\n      return nullptr;\n    }\n";
      }
    }
    return;
  }
  if (children.empty() && child_limit(node.kind) == 1)
    output << "    if (!append(plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 0, 0), "
           << name << ")) return nullptr;\n";
  for (const auto* child : children)
    write_cpp_node(output, document, *child, name, child->id == node.header_action, nullptr, in_repeat);
  if (has_authored_pages(node.kind) && node.initial_page != 0)
    output << "    if (plainroot_ui_" << kind_name(node.kind) << "_set_active_v1("
           << name << ", " << initial_page_index(document, node)
           << ") != PLAINROOT_UI_RESULT_OK) {\n"
           << "      (void)plainroot_ui_widget_destroy_subtree_v1(root);\n      return nullptr;\n    }\n";
  if (node.kind == Kind::view_switcher)
    output << "    record_page(" << name << ", " << literal(page_binding(node)) << ", "
           << page_transition.selected(node)->cpp_constant << ");\n";
  if (node.kind == Kind::carousel)
    output << "    record_paged(" << name << ", " << literal(page_binding(node)) << ");\n";
  if (node.kind == Kind::split_pane)
    for (std::size_t index = children.size(); index < 2; ++index)
      output << "    if (!append(plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 0, 0), "
             << name << ")) return nullptr;\n";
}

void write_cpp_table(std::ostringstream& output, const Node& node, std::string_view parent) {
  output << "    const auto label = copy_translate(" << literal(node.label) << ", "
         << literal(message_context(node.id)) << ");\n";
  for (std::size_t index = 0; index < node.table.columns.size(); ++index) {
    const auto& column = node.table.columns[index];
    output << "    const auto header_" << index << " = copy_translate(" << literal(column.header) << ", "
           << literal(attachment_context(node.id, "table column") + ":" + column.field) << ");\n";
  }
  output << "    const plainroot_ui_table_column_v1 columns[] = {\n";
  for (std::size_t index = 0; index < node.table.columns.size(); ++index) {
    const auto header = "header_" + std::to_string(index);
    output << "        {sizeof(plainroot_ui_table_column_v1), " << header << ".data(), length(" << header
           << "), " << node.table.columns[index].width_weight << ".0F},\n";
  }
  output << "    };\n    static constexpr plainroot_toolkit_model_field_definition_v1 fields[] = {\n";
  for (const auto& column : node.table.columns)
    output << "        {sizeof(plainroot_toolkit_model_field_definition_v1), " << literal(column.field) << ", "
           << column.field.size() << ", PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT},\n";
  const auto count = node.table.columns.size();
  const auto key_type = std::ranges::find(table_key_types, node.table.key_type) - table_key_types.begin();
  output << "    };\n    plainroot_ui_widget* table = nullptr;\n"
         << "    auto* viewport = plainroot_toolkit_model_table_create_v1(context, columns, " << count
         << ", label.data(), length(label), " << node.flex << ".0F, &table);\n"
         << "    if (!append(viewport, " << parent << ")) return nullptr;\n"
         << "    record_table(table, " << literal("table_" + std::to_string(node.id)) << ", "
         << literal(node.table.collection) << ", " << table_key_constants[key_type] << ", fields, " << count << ");\n";
}

void write_cpp_repeat(SourceOutput& output, const Document& document, const Node& node,
                      std::string_view parent) {
  const auto fields = repeat_fields(document, node.id);
  const auto key_type = std::ranges::find(table_key_types, node.repeat.key_type) - table_key_types.begin();
  output << "    static constexpr std::array<plainroot_toolkit_model_field_definition_v1, " << fields->size()
         << "> fields{{\n";
  for (const auto& [field, type] : *fields)
    output << "        {sizeof(plainroot_toolkit_model_field_definition_v1), " << literal(field) << ", "
           << field.size() << ", PLAINROOT_TOOLKIT_MODEL_VALUE_" << (type == "bool" ? "BOOL" : "TEXT") << "},\n";
  output << "    }};\n"
         << "    const plainroot_toolkit_model_repeat_options_v1 options{sizeof(options), "
         << literal(node.repeat.collection) << ", " << node.repeat.collection.size() << ", "
         << table_key_constants[key_type] << ", fields.data(), fields.size(), "
         << node.spacing << ".0F, " << node.flex << ".0F,";
  output << cpp_repeat_builder_start;
  std::vector<NodeSourceRange> template_ranges;
  SourceOutput template_body(output.ranges ? &template_ranges : nullptr);
  for (const auto* child : children_of(document, node.id))
    write_cpp_node(template_body, document, *child, "row", false, nullptr, true);
  const auto source_size = template_body.offset();
  std::istringstream lines(std::move(template_body).str());
  std::vector<std::pair<std::size_t, std::size_t>> line_offsets;
  std::size_t offset = 0;
  for (std::string line; std::getline(lines, line);) {
    if (!line.empty()) output << "          ";
    if (output.ranges) line_offsets.emplace_back(offset, output.offset());
    output << line;
    output << '\n';
    offset += line.size() + 1;
  }
  if (output.ranges) {
    line_offsets.emplace_back(source_size, output.offset());
    const auto translate_offset = [&](std::size_t original) {
      const auto line = std::prev(std::ranges::upper_bound(line_offsets, original, {},
          &std::pair<std::size_t, std::size_t>::first));
      return line->second + original - line->first;
    };
    for (const auto& range : template_ranges)
      output.ranges->push_back({range.node, translate_offset(range.begin), translate_offset(range.end)});
  }
  output << cpp_repeat_builder_end
         << "    plainroot_toolkit_model_repeat* raw = nullptr;\n"
         << "    if (plainroot_toolkit_model_repeat_create_v1(context, " << parent << ", &options, &raw) !=\n"
         << "        PLAINROOT_TOOLKIT_RESULT_OK) { append(nullptr); return nullptr; }\n"
         << "    Host::RepeatOwner repeat(raw);\n"
         << "    if (!append(plainroot_toolkit_model_repeat_get_root_v1(raw), " << parent << ")) return nullptr;\n"
         << "    pending_repeats[repeat_count++] = {std::move(repeat), "
         << literal("repeat_" + std::to_string(node.id)) << "};\n";
}

constexpr std::string_view cpp_menu_helpers = R"cpp(  const auto toggle_menu = [](void* data, plainroot_ui_widget* trigger) {
    auto* menu = static_cast<plainroot_ui_widget*>(data);
    std::uint32_t open = 0;
    if (plainroot_ui_menu_get_open_v1(menu, &open) == PLAINROOT_UI_RESULT_OK &&
        plainroot_ui_menu_set_anchor_v1(menu, trigger) == PLAINROOT_UI_RESULT_OK)
      (void)plainroot_ui_menu_set_open_v1(menu, open == 0);
  };
  const auto own_menu = [&append](plainroot_ui_widget* menu, plainroot_ui_widget* owner) {
    if (menu && plainroot_ui_menu_set_owner_v1(menu, owner) == PLAINROOT_UI_RESULT_OK) return true;
    if (menu) (void)plainroot_ui_widget_destroy_subtree_v1(menu);
    return append(nullptr);
  };
  const auto bind_menu = [&append](plainroot_ui_widget* menu, plainroot_ui_widget* anchor, std::string_view name) {
    return (anchor && plainroot_ui_widget_set_accessible_name_v1(menu, name.data(), length(name)) == PLAINROOT_UI_RESULT_OK &&
        plainroot_ui_menu_set_anchor_v1(menu, anchor) == PLAINROOT_UI_RESULT_OK &&
        plainroot_ui_menu_set_owner_v1(menu, anchor) == PLAINROOT_UI_RESULT_OK) || append(nullptr);
  };
)cpp";

std::string write_cpp_menu(SourceOutput& output, const Document& document, NodeId id, std::string_view owner) {
  const auto name = "menu_" + std::to_string(id);
  output << "    auto* " << name << " = plainroot_ui_menu_create_v1(context, nullptr, 0);\n"
         << "    if (!own_menu(" << name << ", " << owner << ")) return nullptr;\n";
  for (const auto* entry : children_of(document, id)) {
    const NodeRange range(output, entry->id);
    if (entry->kind == Kind::menu_separator) {
      output << "    if (!append(plainroot_ui_menu_separator_create_v1(context, 0), " << name << ")) return nullptr;\n";
      continue;
    }
    const auto item = "menu_item_" + std::to_string(entry->id);
    output << "    {\n"
           << "      const auto label = translate(" << literal(entry->label) << ", "
           << literal(message_context(entry->id)) << ");\n"
           << "      auto* " << item << " = plainroot_ui_menu_item_create_v1(context, label.data(), length(label), 0,\n";
    if (entry->kind == Kind::submenu) {
      output << "          nullptr, nullptr);\n";
    } else {
      output << "          [](void* data, plainroot_ui_widget*) {\n"
             << "            auto& owner = *static_cast<Host*>(data);\n"
             << "            if (owner.action) owner.action(owner.data, " << literal(entry->action) << ");\n"
             << "          }, &host);\n";
    }
    output << "      if (!append(" << item << ", " << name << ")) return nullptr;\n";
    if (entry->disabled || (entry->kind == Kind::submenu && !menu_has_commands(document, entry->id)))
      output << "      if (plainroot_ui_widget_set_enabled_v1(" << item << ", 0) != PLAINROOT_UI_RESULT_OK) {\n"
             << "        (void)append(nullptr);\n        return nullptr;\n      }\n";
    if (entry->kind == Kind::submenu) {
      const auto nested = write_cpp_menu(output, document, entry->id, name);
      output << "      if (plainroot_ui_menu_item_set_submenu_v1(" << item << ", " << nested
             << ") != PLAINROOT_UI_RESULT_OK) {\n"
             << "        (void)append(nullptr);\n        return nullptr;\n      }\n";
    }
    output << "    }\n";
  }
  return name;
}

void write_cpp_menu_button(SourceOutput& output, const Document& document, const Node& node,
                           std::string_view parent) {
  const auto menu = write_cpp_menu(output, document, node.id, "root");
  output << "    const auto label = translate(" << literal(node.label) << ", " << literal(message_context(node.id)) << ");\n"
         << "    auto* trigger = plainroot_ui_" << (node.icon.empty() ? "button" : "icon_button") << "_create_v1(context, ";
  if (!node.icon.empty()) output << icon_constant(node.icon) << ", ";
  output << "label.data(), length(label), " << node.flex << ".0F, toggle_menu, " << menu << ");\n"
         << "    if (!append(trigger, " << parent << ") || !bind_menu(" << menu << ", trigger, label)) return nullptr;\n";
  if (!menu_has_commands(document, node.id))
    output << "    if (plainroot_ui_widget_set_enabled_v1(trigger, 0) != PLAINROOT_UI_RESULT_OK) {\n"
           << "      (void)append(nullptr);\n      return nullptr;\n    }\n";
  if (!node.icon.empty())
    output << "    if (plainroot_ui_widget_set_tooltip_v1(trigger, label.data(), length(label)) != PLAINROOT_UI_RESULT_OK) {\n"
           << "      (void)append(nullptr);\n      return nullptr;\n    }\n";
}

void write_cpp_app_bar(SourceOutput& output, const Document& document, const Node& node,
                       std::string_view parent) {
  output << "    const auto title = copy_translate(" << literal(node.label) << ", " << literal(message_context(node.id)) << ");\n"
         << "    const plainroot_toolkit_app_bar_options_v1 options{sizeof(options), title.data(), length(title), nullptr, 0};\n"
         << "    plainroot_toolkit_app_bar* bar = nullptr;\n"
         << "    if (plainroot_toolkit_app_bar_create_v1(context, &options, &bar) != PLAINROOT_TOOLKIT_RESULT_OK) {\n"
         << "      (void)append(nullptr);\n      return nullptr;\n    }\n"
         << "    const std::unique_ptr<plainroot_toolkit_app_bar, decltype(&plainroot_toolkit_app_bar_destroy)>\n"
         << "        owner(bar, plainroot_toolkit_app_bar_destroy);\n"
         << "    auto* widget = plainroot_toolkit_app_bar_get_widget_v1(bar);\n"
         << "    if (!append(widget, " << parent << ")) return nullptr;\n"
         << "    plainroot_toolkit_app_bar_action_v2 leading{};\n"
         << "    std::array<plainroot_toolkit_app_bar_action_v2, 2> trailing{};\n";
  std::size_t count = 0;
  const auto actions = children_of(document, node.id);
  for (const auto* action : actions) {
    const NodeRange range(output, action->id);
    const bool menu_button = action->kind == Kind::menu_button;
    if (menu_button) write_cpp_menu(output, document, action->id, "root");
    const auto caption = "caption_" + std::to_string(action->id);
    const auto target = action->id == node.header_action ? "leading" : "trailing[" + std::to_string(count++) + "]";
    const bool enabled = !action->disabled && (!menu_button || menu_has_commands(document, action->id));
    output << "    const auto " << caption << " = copy_translate(" << literal(action->label) << ", "
           << literal(message_context(action->id)) << ");\n"
           << "    " << target << " = {sizeof(" << target << "), " << action->id << ", " << icon_constant(action->icon)
           << ", " << caption << ".data(), length(" << caption << "), " << enabled << ",\n";
    if (menu_button) {
      output << "        toggle_menu, menu_" << action->id << "};\n";
    } else {
      output << "        [](void* data, plainroot_ui_widget*) {\n"
             << "          auto& owner = *static_cast<Host*>(data);\n"
             << "          if (owner.action) owner.action(owner.data, " << literal(action->action) << ");\n"
             << "        }, &host};\n";
    }
  }
  output << "    if (plainroot_toolkit_app_bar_set_actions_v2(bar, leading.action_id ? &leading : nullptr, trailing.data(), "
         << count << ") != PLAINROOT_TOOLKIT_RESULT_OK ||\n"
         << "        plainroot_ui_widget_set_flex_v1(widget, " << node.flex << ".0F) != PLAINROOT_UI_RESULT_OK) {\n"
         << "      (void)append(nullptr);\n      return nullptr;\n    }\n";
  for (const auto* action : actions)
    if (action->kind == Kind::menu_button)
      output << "    if (!bind_menu(menu_" << action->id << ", plainroot_toolkit_app_bar_get_action_v1(bar, "
             << action->id << "), caption_" << action->id << ")) return nullptr;\n";
}

void write_cpp_node(SourceOutput& output, const Document& document, const Node& node,
                    std::string_view parent, bool header_action, const Node* form, bool in_repeat) {
  const NodeRange range(output, node.id);
  output << "\n  {  // Widget " << node.id << "\n";
  if (node.kind == Kind::repeat) {
    write_cpp_repeat(output, document, node, parent);
    output << "  }\n";
    return;
  }
  if (node.kind == Kind::table) {
    write_cpp_table(output, node, parent);
    output << "  }\n";
    return;
  }
  if (node.kind == Kind::app_bar || node.kind == Kind::menu_button) {
    if (node.kind == Kind::app_bar) write_cpp_app_bar(output, document, node, parent);
    else write_cpp_menu_button(output, document, node, parent);
    output << "  }\n";
    return;
  }
  if (node.kind == Kind::form_field) {
    const auto name = "form_" + std::to_string(node.id);
    output << "    const auto caption = copy_translate(" << literal(node.label) << ", "
           << literal(message_context(node.id)) << ");\n";
    if (!node.form_description.empty())
      output << "    const auto supporting = translate(" << literal(node.form_description) << ", "
             << literal(attachment_context(node.id, "supporting text")) << ");\n";
    output << "    auto* " << name << " = plainroot_ui_form_field_create_v1(\n"
           << "        context, caption.data(), length(caption), "
           << (node.form_description.empty() ? "nullptr, 0" : "supporting.data(), length(supporting)") << ", "
           << node.form_spacing << ".0F, " << node.flex << ".0F);\n"
           << "    if (!append(" << name << ", " << parent << ")) return nullptr;\n";
    write_cpp_node(output, document, *children_of(document, node.id).front(), name, false, &node);
    output << "  }\n";
    return;
  }
  if (is_layout(node.kind)) {
    write_cpp_layout(output, document, node, parent, in_repeat);
    output << "  }\n";
    return;
  }
  if (is_date_time_picker(node.kind)) {
    write_cpp_picker(output, node, parent);
    output << "  }\n";
    return;
  }
  if (in_repeat && !node.model_field.empty() && node.kind != Kind::row_selection) {
    output << "    const auto* field = repeat_field(schema, item, " << literal(node.model_field) << ");\n"
           << "    if (!field) return nullptr;\n"
           << "    const std::string_view label{field->value.text.data, field->value.text.size};\n";
  } else if (node.kind != Kind::slot && node.kind != Kind::paragraph && node.kind != Kind::divider &&
      node.kind != Kind::pagination && !node.decorative && (!form || node.placeholder.empty()))
    output << "    const auto label = translate(" << literal(node.label) << ", "
           << literal(message_context(node.id)) << ");\n";
  const auto* appearance = appearance_option(node);
  switch (node.kind) {
    case Kind::row_selection:
      output << "    const auto* selected = repeat_field(schema, item, " << literal(node.model_field) << ");\n"
             << "    if (!selected) return nullptr;\n"
             << "    if (!append(plainroot_ui_checkbox_create_v1(context, label.data(), length(label),\n"
             << "          selected->value.boolean, " << node.flex << ".0F, [](void* data, plainroot_ui_widget*) {\n"
             << "            dispatch_repeat_action(data, " << literal(node.action) << ");\n"
             << "          }, row_event), " << parent << ")) return nullptr;\n";
      break;
    case Kind::pagination:
      write_cpp_paging_labels(output, node);
      output << "    auto* widget = plainroot_ui_pagination_create_v1(context,\n"
             << "        previous.data(), length(previous), next.data(), length(next),\n"
             << "        title.data(), length(title), " << node.flex << ".0F, nullptr, nullptr);\n"
             << "    if (!append(widget, " << parent << ")) return nullptr;\n"
             << "    if (plainroot_ui_pagination_set_page_count_v1(widget, " << node.page_count << "U) != PLAINROOT_UI_RESULT_OK ||\n"
             << "        plainroot_ui_pagination_set_page_v1(widget, " << node.page_index << "U) != PLAINROOT_UI_RESULT_OK) {\n"
             << "      append(nullptr);\n      return nullptr;\n    }\n"
             << "    record_paged(widget, " << literal(page_binding(node)) << ");\n";
      break;
    case Kind::divider:
      output << "    if (!append(plainroot_ui_divider_create_v1(context, "
             << (appearance ? appearance->cpp_constant : divider_orientations.front().cpp_constant)
             << ", PLAINROOT_UI_COLOR_OUTLINE_VARIANT_V3, 0.0F), " << parent << ")) return nullptr;\n";
      break;
    case Kind::label:
      output << (appearance ? "    auto* widget = " : "    if (!append(")
             << "plainroot_ui_label_create_v1(context, label.data(), length(label),\n"
             << "            PLAINROOT_UI_COLOR_ON_SURFACE_V3, " << node.flex << ".0F)";
      if (appearance) output << ";\n    if (!append(widget";
      output << ", " << parent << ")) return nullptr;\n";
      if (appearance) write_cpp_appearance(output, "plainroot_ui_label_set_typography_v1", *appearance);
      break;
    case Kind::paragraph:
      output << "    const auto text = translate(" << literal(node.value) << ", "
             << literal(paragraph_context(node.id)) << ");\n"
             << "    auto* paragraph = plainroot_ui_rich_text_create_v1(context, 0, 0);\n"
             << "    if (!append(paragraph, " << parent << ")) return nullptr;\n"
             << "    if (plainroot_ui_rich_text_append_v1(paragraph, text.data(), length(text),\n"
             << "          PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0, nullptr, 0, nullptr, nullptr) !=\n"
             << "        PLAINROOT_UI_RESULT_OK) {\n"
             << "      (void)plainroot_ui_widget_destroy_subtree_v1(root);\n"
             << "      return nullptr;\n"
             << "    }\n";
      break;
    case Kind::link:
      output << "    if (!append(plainroot_ui_link_create_v1(context, label.data(), length(label),\n"
             << "            " << literal(node.action) << ", " << node.action.size() << ", "
             << node.flex << ".0F, link_action, &host), " << parent << ")) return nullptr;\n";
      break;
    case Kind::image:
      output << "    auto* widget = plainroot_ui_image_create_v2(context, 0, 1, 1, "
             << node.image_width << ".0F, " << node.image_height << ".0F, "
             << (appearance ? appearance : &image_fits.front())->cpp_constant << ", "
             << (node.decorative ? "nullptr, 0, 1, " : "label.data(), length(label), 0, ")
             << node.flex << ".0F);\n"
             << "    if (!append(widget, " << parent << ")) return nullptr;\n"
             << "    record_image(widget, " << literal(node.image_resource) << ");\n";
      break;
    case Kind::icon:
      output << "    if (!append(plainroot_ui_icon_create_v2(context, " << icon_constant(node.icon)
             << ", " << node.icon_size << ".0F, " << (appearance ? appearance : &icon_colors.front())->cpp_constant
             << ", " << (node.decorative ? "nullptr, 0, 1, " : "label.data(), length(label), 0, ")
             << node.flex << ".0F), " << parent << ")) return nullptr;\n";
      break;
    case Kind::rich_text:
      output << "    auto* widget = plainroot_ui_rich_text_create_v1(context, 0.0F, " << node.flex << ".0F);\n"
             << "    if (!append(widget, " << parent << ")) return nullptr;\n"
             << "    if (plainroot_ui_widget_set_accessible_name_v1(widget, label.data(), length(label)) != PLAINROOT_UI_RESULT_OK) {\n"
             << "      append(nullptr);\n      return nullptr;\n    }\n";
      for (const auto& span : node.spans)
        output << "    if (append_rich_span(widget, " << literal(span.id) << ", " << literal(span_context(node.id))
               << ", " << literal(span.text) << ", " << rich_text_style(span.style)->cpp_constant
               << ", " << literal(span.action) << ") != PLAINROOT_UI_RESULT_OK) {\n"
               << "      append(nullptr);\n      return nullptr;\n    }\n";
      break;
    case Kind::code_block:
      output << "    const std::string_view source = " << literal(node.value) << ";\n"
             << "    auto* widget = plainroot_ui_code_block_create_v1(context, source.data(), length(source), "
             << node.viewport_width << ".0F, " << node.visible_lines << ", " << node.flex << ".0F);\n"
             << "    if (!append(widget, " << parent << ")) return nullptr;\n"
             << "    if (plainroot_ui_widget_set_accessible_name_v1(widget, label.data(), length(label)) !=\n"
             << "        PLAINROOT_UI_RESULT_OK) {\n"
             << "      (void)plainroot_ui_widget_destroy_subtree_v1(root);\n"
             << "      return nullptr;\n"
             << "    }\n";
      break;
    case Kind::progress_indicator:
      output << "    auto* widget = plainroot_ui_progress_indicator_create_v1(context, "
             << (appearance ? appearance->cpp_constant : progress_shapes.front().cpp_constant)
             << ", " << (node.indeterminate ? 0 : 1) << ", "
             << number_literal(node.progress_percent / 100.0) << ", " << node.flex << ".0F);\n"
             << "    if (!append(widget, " << parent << ")) return nullptr;\n"
             << "    if (plainroot_ui_widget_set_accessible_name_v1(widget, label.data(), length(label)) !=\n"
             << "        PLAINROOT_UI_RESULT_OK) {\n"
             << "      (void)plainroot_ui_widget_destroy_subtree_v1(root);\n"
             << "      return nullptr;\n"
             << "    }\n"
             << "    record_progress(widget, " << literal(progress_binding(node)) << ");\n";
      break;
    case Kind::markdown: {
      const auto group = parent == "root" ? "root" : "markdown_group";
      if (parent != "root")
        output << "    auto* markdown_group = plainroot_ui_box_create_v1(\n"
               << "        context, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);\n"
               << "    if (!append(markdown_group, " << parent << ")) return nullptr;\n";
      output << "    if (!append(plainroot_ui_label_create_v1(context, label.data(), length(label),\n"
             << "            PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F), " << group << ")) return nullptr;\n"
             << "    auto* slot = plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F);\n"
             << "    if (!append(slot, " << group << ")) return nullptr;\n"
             << "    if (host.slot) host.slot(host.data, " << literal(slot_id(node.id)) << ", slot);\n";
      break;
    }
    case Kind::slot:
      output << "    auto* slot = plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);\n"
             << "    if (!append(slot, " << parent << ")) return nullptr;\n"
             << "    if (host.slot) host.slot(host.data, " << literal(node.value) << ", slot);\n";
      break;
    case Kind::text_field:
    case Kind::search_field:
    case Kind::password_field:
    case Kind::text_area:
    case Kind::validated_text: {
      const bool legacy_required = node.kind == Kind::validated_text;
      const bool required = legacy_required || (form && !form->required_message.empty());
      const bool multiline = node.kind == Kind::text_area;
      output << "    constexpr std::string_view initial = " << literal(node.value) << ";\n";
      if (legacy_required)
        output << "    auto* group = plainroot_ui_form_field_create_v1(\n"
               << "        context, label.data(), length(label), nullptr, 0, 8, 0);\n";
      else if (!form)
        output << "    auto* group = plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 4, 0);\n";
      if (!form) output << "    if (!append(group, " << parent << ")) return nullptr;\n";
      if (!form && !legacy_required)
        output << "    if (!append(plainroot_ui_label_create_v1(context, label.data(), length(label),\n"
               << "            PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F), group)) return nullptr;\n";
      if (!node.placeholder.empty())
        output << "    const auto hint = translate(" << literal(node.placeholder) << ", "
               << literal(placeholder_context(node.id)) << ");\n";
      if (multiline) {
        output << "    auto* field = plainroot_ui_text_area_create_v1(context, initial.data(), length(initial),\n"
               << (node.placeholder.empty() ? "        \"\", 0, " : "        hint.data(), length(hint), ")
               << node.max_bytes << ", " << node.visible_lines << ", 0.0F,\n";
      } else if (is_field_variant(node.kind)) {
        output << "    auto* field = plainroot_ui_" << kind_name(node.kind)
               << "_create_v1(context, initial.data(), length(initial),\n"
               << (node.placeholder.empty() ? "        \"\", 0, " : "        hint.data(), length(hint), ")
               << node.max_bytes << ", 0.0F,\n";
      } else {
        output << "    auto* field = plainroot_ui_text_field_create_v1(context, initial.data(), length(initial),\n"
               << "        \"\", 0, " << maximum_value_bytes << ", 0.0F,\n";
      }
      output << "        [](void* data, plainroot_ui_widget* widget) {\n"
             << "          auto& owner = *static_cast<Host*>(data);\n"
             << (required ? "          if (owner.validation_started) (void)validate(owner);\n" : "")
             << "          const char* value = nullptr;\n"
             << "          std::uint32_t size = 0;\n"
             << "          if (owner.text_changed &&\n"
             << "              plainroot_ui_text_field_get_text_v1(widget, &value, &size) == PLAINROOT_UI_RESULT_OK)\n"
             << "            owner.text_changed(owner.data, " << literal(binding_id(node.id))
             << ", value ? std::string_view(value, size) : std::string_view{});\n"
             << "        }, &host);\n";
      if (!form) output << "    if (!append(field, group)) return nullptr;\n";
      if (!node.placeholder.empty()) {
        // The host may reuse its translation buffer for the placeholder.
        output << "    const auto accessible_name = translate(" << literal(node.label) << ", "
               << literal(message_context(node.id)) << ");\n"
               << "    plainroot_ui_widget_set_accessible_name_v1(field, accessible_name.data(), length(accessible_name));\n";
      } else {
        output << "    plainroot_ui_widget_set_accessible_name_v1(field, label.data(), length(label));\n";
      }
      if (form) {
        output << "    if (!append(field, " << parent << ")) return nullptr;\n";
        if (required)
          output << "    record_form_rule(" << parent << ", field, " << literal(form->required_message) << ", "
                 << literal("Designer validation " + std::to_string(form->id)) << ");\n";
      } else if (legacy_required) {
        output << "    host.required_fields[host.field_count++] = {field, group, "
               << literal(node.required_message) << ", "
               << literal("Designer validation " + std::to_string(node.id)) << "};\n";
      }
      if (is_field_variant(node.kind) && !node.action.empty())
        output << "    if (plainroot_ui_text_field_set_submit_callback_v1(field,\n"
               << "        [](void* data, plainroot_ui_widget*) {\n"
               << "          auto& owner = *static_cast<Host*>(data);\n"
               << "          if (owner.action) owner.action(owner.data, " << literal(node.action) << ");\n"
               << "        }, &host) != PLAINROOT_UI_RESULT_OK) {\n"
               << "      (void)plainroot_ui_widget_destroy_subtree_v1(root);\n      return nullptr;\n    }\n";
      break;
    }
    case Kind::slider:
    case Kind::number_stepper: {
      const auto& range = node.numeric;
      output << "    auto* control = plainroot_ui_" << kind_name(node.kind)
             << "_create_v1(context, label.data(), length(label),\n        "
             << number_literal(range.minimum) << ", " << number_literal(range.maximum)
             << ", " << number_literal(range.step) << ", " << number_literal(range.initial)
             << ", 0, number_changed, &host);\n"
             << "    if (!append(control, " << parent << ")) return nullptr;\n"
             << "    host.numbers[host.number_count++] = {control, " << literal(numeric_binding(node))
             << (node.kind == Kind::slider ? ", true};\n" : ", false};\n");
      break;
    }
    case Kind::navigation_drawer: {
      output << "    auto* drawer = plainroot_ui_navigation_drawer_create_v1(context, " << node.flex << ".0F,\n"
             << "        [](void* data, plainroot_ui_widget* widget) {\n"
             << "          auto& owner = *static_cast<Host*>(data);\n"
             << "          std::int32_t value = 0;\n"
             << "          std::uint32_t selected = 0;\n"
             << "          if (!owner.action || owner.syncing_numbers ||\n"
             << "              plainroot_ui_navigation_drawer_get_value_v1(widget, &value, &selected) !=\n"
             << "                  PLAINROOT_UI_RESULT_OK || !selected) return;\n"
             << "          switch (value) {\n";
      for (const auto& option : node.selection.options)
        output << "            case " << option.value << ": owner.action(owner.data, "
               << literal("route." + option.route) << "); break;\n";
      output << "          }\n"
             << "        }, &host);\n"
             << "    if (!append(drawer, " << parent << ")) return nullptr;\n";
      for (const auto& option : node.selection.options) {
        output << "    {\n"
               << "      const auto text = translate(" << literal(option.label) << ", "
               << literal(option_context(node.id, option.value)) << ");\n"
               << "      if (!append(plainroot_ui_navigation_drawer_item_create_v2(context, text.data(), length(text), "
               << option.value << ", " << (option.icon.empty() ? "0" : icon_constant(option.icon))
               << ", 0), drawer)) return nullptr;\n"
               << "    }\n";
      }
      output << "    host.syncing_numbers = true;\n"
             << "    const auto initial = plainroot_ui_navigation_drawer_set_value_v1(drawer, " << node.selection.initial << ");\n"
             << "    host.syncing_numbers = false;\n"
             << "    if (initial != PLAINROOT_UI_RESULT_OK ||\n"
             << "        plainroot_ui_navigation_drawer_set_compact_v1(drawer, " << node.selection.compact << ") != PLAINROOT_UI_RESULT_OK ||\n"
             << "        plainroot_ui_widget_set_accessible_name_v1(drawer, label.data(), length(label)) != PLAINROOT_UI_RESULT_OK) {\n"
             << "      (void)append(nullptr);\n"
             << "      return nullptr;\n"
             << "    }\n";
      break;
    }
    case Kind::dropdown:
    case Kind::radio_group:
    case Kind::list_box:
    case Kind::button_group: {
      const auto type = kind_name(node.kind);
      output << "    auto* group = plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 4, "
             << node.flex << ");\n"
             << "    if (!append(group, " << parent << ")) return nullptr;\n"
             << "    if (!append(plainroot_ui_label_create_v1(context, label.data(), length(label),\n"
             << "            PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F), group)) return nullptr;\n"
             << "    auto* control = plainroot_ui_" << type << "_create_v1(context, ";
      if (node.kind == Kind::dropdown) {
        output << "label.data(), length(label), 0,\n";
      } else {
        if (node.kind != Kind::button_group) output << node.spacing << ".0F, ";
        output << node.flex << ".0F,\n";
      }
      output << "        [](void* data, plainroot_ui_widget* widget) {\n"
             << "          auto& owner = *static_cast<Host*>(data);\n"
             << "          std::int32_t value = 0;\n"
             << "          std::uint32_t selected = 0;\n"
             << "          if (!owner.syncing_numbers && owner.number_changed &&\n"
             << "              plainroot_ui_" << type << "_get_value_v1(widget, &value, &selected) == PLAINROOT_UI_RESULT_OK && selected)\n"
             << "            owner.number_changed(owner.data, " << literal(binding_id(node.id)) << ", value);\n"
             << "        }, &host);\n"
             << "    if (!append(control, group)) return nullptr;\n"
             << "    plainroot_ui_widget_set_accessible_name_v1(control, label.data(), length(label));\n";
      for (const auto& option : node.selection.options) {
        output << "    {\n"
               << "      const auto text = translate(" << literal(option.label) << ", "
               << literal(option_context(node.id, option.value)) << ");\n"
               << "      if (!append(plainroot_ui_" << selection_option_name(node.kind)
               << (option.icon.empty() ? "_create_v1" : "_create_v2")
               << "(context, text.data(), length(text), " << option.value << ", ";
        if (!option.icon.empty()) output << icon_constant(option.icon) << ", ";
        output << "0), control)) return nullptr;\n"
               << "    }\n";
      }
      output << "    host.syncing_numbers = true;\n"
             << "    const auto initial = plainroot_ui_" << type << "_set_value_v1(control, " << node.selection.initial << ");\n"
             << "    host.syncing_numbers = false;\n"
             << "    if (initial != PLAINROOT_UI_RESULT_OK) {\n"
             << "      (void)plainroot_ui_widget_destroy_subtree_v1(root);\n"
             << "      return nullptr;\n"
             << "    }\n";
      break;
    }
    case Kind::toggle:
    case Kind::checkbox:
    case Kind::toggle_icon_button:
    case Kind::filter_chip: {
      const auto type = kind_name(node.kind);
      const bool filter = node.kind == Kind::filter_chip;
      const bool attached = has_attachments(node);
      output << (attached ? "    auto* widget = plainroot_ui_" : "    if (!append(plainroot_ui_");
      if (filter) output << "chip_create_v2(context, PLAINROOT_UI_CHIP_FILTER, ";
      else output << type << "_create_v1(context, ";
      if (supports_icon(node.kind)) output << icon_constant(node.icon) << ", ";
      output << "label.data(), length(label), " << (node.checked ? '1' : '0') << ", ";
      if (filter) output << (node.hide_selection_indicator ? '0' : '1') << ", ";
      output << node.flex << ".0F,\n"
             << "        [](void* data, plainroot_ui_widget* widget) {\n"
             << "          auto& owner = *static_cast<Host*>(data);\n"
             << "          std::uint32_t checked = 0;\n"
             << "          if (owner.toggle_changed &&\n"
             << "              plainroot_ui_";
      if (filter) output << "chip_get_selected_v1";
      else output << (supports_icon(node.kind) ? "icon_button" : type) << "_get_checked_v1";
      output << "(widget, &checked) == PLAINROOT_UI_RESULT_OK)\n"
             << "            owner.toggle_changed(owner.data, " << literal(binding_id(node.id))
             << ", checked != 0);\n"
             << "        }, &host)";
      if (attached) output << ";\n    if (!append(widget";
      output << ", " << parent << ")) return nullptr;\n";
      if (attached) write_cpp_attachments(output, node);
      break;
    }
    case Kind::button:
    case Kind::split_button:
    case Kind::assist_chip:
    case Kind::suggestion_chip:
    case Kind::input_chip:
    case Kind::icon_button:
    case Kind::fab:
    case Kind::extended_fab: {
      const bool split = node.kind == Kind::split_button;
      const bool text_style = (node.kind == Kind::button || split) && appearance;
      const bool named = text_style || header_action || has_attachments(node);
      const auto* face = chip_face(node.kind);
      output << (named ? "    auto* widget = " : "    if (!append(") << "plainroot_ui_";
      if (face) output << "chip_create_v2(context, " << face->cpp_constant << ", ";
      else output << kind_name(node.kind) << "_create_v1(context, ";
      if (supports_icon(node.kind)) output << icon_constant(node.icon) << ", ";
      output << "label.data(), length(label), ";
      if (face) output << "0, 0, ";
      if (node.kind == Kind::fab)
        output << (appearance ? appearance->cpp_constant : fab_sizes.front().cpp_constant) << ", ";
      const auto callback = [&](std::string_view action) {
        output << "        [](void* data, plainroot_ui_widget*) {\n";
        if (in_repeat)
          output << "          dispatch_repeat_action(data, " << literal(action) << ");\n";
        else
          output << "          auto& owner = *static_cast<Host*>(data);\n"
                 << "          if (owner.action) owner.action(owner.data, " << literal(action) << ");\n";
        output << "        },";
      };
      output << node.flex << ".0F,\n";
      callback(node.action);
      if (split) {
        output << '\n';
        callback(node.secondary_action);
      }
      output << (in_repeat ? " row_event)" : " &host)");
      if (named) output << ";\n    if (!append(widget";
      output << ", " << parent << ")) return nullptr;\n";
      if (text_style) write_cpp_appearance(output, "plainroot_ui_button_set_style_v1", *appearance);
      if (has_attachments(node)) write_cpp_attachments(output, node, in_repeat);
      if (header_action)
        output << "    if (plainroot_ui_disclosure_set_header_action_v1(" << parent << ", widget) != PLAINROOT_UI_RESULT_OK) {\n"
               << "      (void)plainroot_ui_widget_destroy_subtree_v1(root);\n      return nullptr;\n    }\n";
      break;
    }
    default: break;
  }
  output << "  }\n";
}

void write_lua_attachments(std::ostringstream& output, const Node& node) {
  const auto text = [&node](std::string_view value, std::string_view property) {
    return localized_lua(value, attachment_context(node.id, property));
  };
  if (!node.tooltip.text.empty()) {
    output << ", tooltip = { text = " << text(node.tooltip.text, "tooltip");
    if (!node.tooltip.supporting_text.empty())
      output << ", supporting_text = " << text(node.tooltip.supporting_text, "tooltip details");
    output << " }";
  }
  if (!node.badge.description.empty()) {
    output << ", badge = { description = " << text(node.badge.description, "badge description");
    if (!node.badge.label.empty()) output << ", label = " << text(node.badge.label, "badge label");
    output << " }";
  }
}

void write_lua_node(SourceOutput& output, const Document& document, const Node& node,
                    bool top_level = false, bool form_input = false);

void write_lua_paging_labels(std::ostringstream& output, const Node& node) {
  output << ", accessible_name = " << localized_lua(node.label, message_context(node.id))
         << ", previous_label = " << localized_lua(node.previous_label, attachment_context(node.id, "previous button"))
         << ", next_label = " << localized_lua(node.next_label, attachment_context(node.id, "next button"))
         << ", page_binding = " << literal(page_binding(node));
}

void write_lua_picker(std::ostringstream& output, const Node& node) {
  const auto& picker = node.picker;
  output << "{ type = " << literal(kind_name(node.kind))
         << ", binding = " << literal(picker_binding(node))
         << ", accessible_name = " << localized_lua(node.label, message_context(node.id))
         << ", value = " << literal(node.value);
  for (const auto& property : picker_range_properties)
    if (!(picker.*property.value).empty())
      output << ", " << property.key << " = " << literal(picker.*property.value);
  if (node.kind == Kind::date_picker) {
    if (!picker.today.empty()) output << ", today = " << literal(picker.today);
    if (!picker.calendar.empty()) output << ", calendar = " << literal(picker.calendar);
    if (picker.first_weekday) output << ", first_weekday = " << *picker.first_weekday;
  } else {
    if (picker.hour_cycle != 24) output << ", hour_cycle = " << picker.hour_cycle;
    if (!picker.mode.empty()) output << ", mode = " << literal(picker.mode);
    for (const auto& property : time_picker_labels)
      if (const auto& text = picker.*property.value; !text.empty())
        output << ", " << property.key << " = " << localized_lua(text, attachment_context(node.id, property.key));
  }
  if (node.flex != 0) output << ", flex = " << node.flex;
  output << " }";
}

void write_lua_layout(SourceOutput& output, const Document& document, const Node& node) {
  const auto children = children_of(document, node.id);
  output << "{ type = " << literal(kind_name(node.kind));
  if (node.kind == Kind::carousel) write_lua_paging_labels(output, node);
  if (node.kind == Kind::responsive) {
    output << ", default = ";
    if (children.empty()) output << "{ type = \"column\" }";
    else write_lua_node(output, document, *children.back());
    if (children.size() == 2) {
      output << ", rules = { { when = { max_width = " << node.breakpoint << " }, view = ";
      write_lua_node(output, document, *children.front());
      output << " } }";
    }
    output << " }";
    return;
  }
  if (node.kind == Kind::row || node.kind == Kind::column || node.kind == Kind::adaptive_grid ||
      node.kind == Kind::grid || node.kind == Kind::wrap || node.kind == Kind::adaptive_box ||
      node.kind == Kind::centered_row)
    output << ", spacing = " << node.spacing;
  if (node.kind == Kind::grid || node.kind == Kind::wrap)
    output << ", row_spacing = " << node.row_spacing;
  if (node.kind == Kind::grid) output << ", columns = " << node.columns;
  if (node.kind == Kind::adaptive_box) output << ", breakpoint = " << node.breakpoint;
  for (const auto& property : layout_choices)
    if (property.kind == node.kind && !(node.*property.value).empty())
      output << ", " << property.key << " = " << literal(node.*property.value);
  if (node.kind == Kind::padding) output << ", padding = " << node.padding;
  if (!node.appearance.empty())
    output << ", " << appearance_key(node.kind) << " = " << literal(node.appearance);
  if (node.kind == Kind::scroll) output << ", flex = 1";
  if (node.kind == Kind::tab_page || node.kind == Kind::disclosure)
    output << ", label = " << localized_lua(node.label, message_context(node.id));
  else if (has_layout_name(node.kind) && node.kind != Kind::carousel)
    output << ", accessible_name = " << localized_lua(node.label, message_context(node.id));
  if (has_authored_pages(node.kind) && node.initial_page != 0)
    output << ", initial_index = " << initial_page_index(document, node);
  if (node.kind == Kind::view_switcher)
    output << ", page_binding = " << literal(page_binding(node));
  if (node.kind == Kind::disclosure) {
    if (node.expanded) output << ", expanded = true";
    if (node.header_action != 0)
      output << ", header_action_index = " << (std::ranges::find(children, node.header_action, &Node::id) - children.begin());
  }
  if (node.kind == Kind::split_pane)
    output << ", first_percent = " << node.first_percent << ", first_minimum = " << node.first_minimum
           << ", second_minimum = " << node.second_minimum << ", divider_size = " << node.divider_size;
  if (is_scroll_area(node.kind)) {
    if (node.viewport_width != 0) output << ", viewport_width = " << node.viewport_width;
    if (node.viewport_height != 0) output << ", viewport_height = " << node.viewport_height;
    if (node.content_width != 0)
      output << ", content_width = " << node.content_width << ", content_height = " << node.content_height;
  }
  if (node.flex != 0) output << ", flex = " << node.flex;
  if (node.kind == Kind::adaptive_grid)
    output << ", min_column_width = " << node.minimum_width << ", max_columns = " << node.columns;
  output << ", children = {";
  if (children.empty() && child_limit(node.kind) == 1)
    output << " { type = \"column\" }";
  for (const auto* child : children) {
    output << " ";
    write_lua_node(output, document, *child);
    output << ",";
  }
  if (node.kind == Kind::split_pane)
    for (std::size_t index = children.size(); index < 2; ++index)
      output << " { type = \"column\" },";
  output << " } }";
}

void write_lua_menu(SourceOutput& output, const Document& document, NodeId menu, std::string_view indent) {
  output << "{\n";
  const auto entry_indent = std::string(indent) + "  ";
  for (const auto* entry : children_of(document, menu)) {
    const NodeRange range(output, entry->id);
    output << entry_indent;
    if (entry->kind == Kind::menu_separator) {
      output << "{ type = \"separator\" },\n";
      continue;
    }
    output << "{ type = " << literal(entry->kind == Kind::submenu ? "submenu" : "item")
           << ", label = " << localized_lua(entry->label, message_context(entry->id));
    if (entry->disabled) output << ", enabled = false";
    if (entry->kind == Kind::submenu) {
      output << ", items = ";
      write_lua_menu(output, document, entry->id, entry_indent);
    } else {
      output << ", action = " << literal(entry->action);
    }
    output << " },\n";
  }
  output << indent << "}";
}

void write_lua_bar_action(SourceOutput& output, const Document& document, const Node& action,
                          std::string_view indent) {
  const NodeRange range(output, action.id);
  output << "{ id = " << action.id << ", label = " << localized_lua(action.label, message_context(action.id))
         << ", icon = " << literal(action.icon);
  if (action.disabled) output << ", enabled = false";
  if (action.kind == Kind::menu_button) {
    output << ", menu = ";
    write_lua_menu(output, document, action.id, indent);
  } else {
    output << ", action = " << literal(action.action);
  }
  output << " }";
}

void write_lua_node(SourceOutput& output, const Document& document, const Node& node,
                    bool top_level, bool form_input) {
  const NodeRange range(output, node.id);
  if (node.kind == Kind::app_bar) {
    output << "{ type = \"app_bar\", title = " << localized_lua(node.label, message_context(node.id));
    if (node.flex != 0) output << ", flex = " << node.flex;
    if (const auto* leading = find_node(document, node.header_action)) {
      output << ",\n        leading = ";
      write_lua_bar_action(output, document, *leading, "        ");
    }
    output << ",\n        actions = {\n";
    for (const auto* child : children_of(document, node.id)) {
      if (child->id == node.header_action) continue;
      output << "          ";
      write_lua_bar_action(output, document, *child, "          ");
      output << ",\n";
    }
    output << "        } }";
    return;
  }
  if (node.kind == Kind::menu_button) {
    output << "{ type = \"menu_button\", text = " << localized_lua(node.label, message_context(node.id));
    if (!node.icon.empty()) output << ", icon = " << literal(node.icon);
    if (node.flex != 0) output << ", flex = " << node.flex;
    output << ", items = ";
    write_lua_menu(output, document, node.id, "      ");
    output << " }";
    return;
  }
  if (node.kind == Kind::repeat) {
    output << "{ type = \"repeat\", collection = " << literal(node.repeat.collection)
           << ", key_type = " << literal(node.repeat.key_type) << ", spacing = " << node.spacing;
    if (node.flex != 0) output << ", flex = " << node.flex;
    output << ", template = ";
    const auto children = children_of(document, node.id);
    if (children.empty()) output << "{ type = \"column\", spacing = 0 }";
    else write_lua_node(output, document, *children.front());
    output << " }";
    return;
  }
  if (node.kind == Kind::form_field) {
    const auto* child = children_of(document, node.id).front();
    output << "{ type = \"form_field\", label = " << localized_lua(node.label, message_context(node.id))
           << ", binding = " << literal(binding_id(child->id)) << ", spacing = " << node.form_spacing;
    if (node.flex != 0) output << ", flex = " << node.flex;
    if (!node.form_description.empty())
      output << ", description = " << localized_lua(node.form_description, attachment_context(node.id, "supporting text"));
    if (!node.required_message.empty())
      output << ", rules = { { type = \"required\", message = "
             << localized_lua(node.required_message, "Designer validation " + std::to_string(node.id)) << " } }";
    output << ", children = { ";
    write_lua_node(output, document, *child, false, true);
    output << " } }";
    return;
  }
  if (is_layout(node.kind)) {
    write_lua_layout(output, document, node);
    return;
  }
  if (is_date_time_picker(node.kind)) {
    write_lua_picker(output, node);
    return;
  }
  const auto label = node.model_field.empty() || node.kind == Kind::row_selection
      ? localized_lua(node.label, message_context(node.id))
      : "{ item = " + literal(node.model_field) + " }";
  if (form_input) {
    output << "{ type = " << literal(kind_name(node.kind)) << ", binding = " << literal(binding_id(node.id))
           << ", value = " << literal(node.value) << ", accessible_name = " << label
           << ", max_bytes = " << node.max_bytes;
    if (node.kind == Kind::text_area) {
      output << ", visible_lines = " << node.visible_lines;
      if (!node.placeholder.empty()) output << ", placeholder = "
          << localized_lua(node.placeholder, placeholder_context(node.id));
    }
    output << " }";
    return;
  }
  switch (node.kind) {
    case Kind::row_selection:
      output << "{ type = \"row_selection\", text = " << label << ", checked = { item = "
             << literal(node.model_field) << " }, action = " << literal(node.action)
             << ", arguments = { item_key = { key = true } }";
      if (node.flex != 0) output << ", flex = " << node.flex;
      output << " }";
      break;
    case Kind::pagination:
      output << "{ type = \"pagination\"";
      write_lua_paging_labels(output, node);
      output << ", page_count = " << node.page_count << ", page_index = " << node.page_index;
      if (node.flex != 0) output << ", flex = " << node.flex;
      output << " }";
      break;
    case Kind::divider:
      output << "{ type = \"divider\"";
      if (!node.appearance.empty()) output << ", orientation = " << literal(node.appearance);
      output << " }";
      break;
    case Kind::label:
      output << "{ type = \"label\", text = " << label;
      if (!node.appearance.empty()) output << ", typography = " << literal(node.appearance);
      if (node.flex != 0) output << ", flex = " << node.flex;
      output << " }";
      break;
    case Kind::paragraph:
      output << "{ type = \"paragraph\", text = " << localized_lua(node.value, paragraph_context(node.id)) << " }";
      break;
    case Kind::link:
      output << "{ type = \"link\", text = " << label << ", action = " << literal(node.action);
      if (node.flex != 0) output << ", flex = " << node.flex;
      output << " }";
      break;
    case Kind::table:
      output << "{ type = \"table\", accessible_name = " << label
             << ", collection = " << literal(node.table.collection)
             << ", key_type = " << literal(node.table.key_type) << ", columns = {";
      for (const auto& column : node.table.columns)
        output << " { field = " << literal(column.field) << ", header = "
               << localized_lua(column.header, attachment_context(node.id, "table column") + ":" + column.field)
               << ", width_weight = " << column.width_weight << " },";
      output << " }";
      if (node.flex != 0) output << ", flex = " << node.flex;
      output << " }";
      break;
    case Kind::image:
    case Kind::icon:
      output << "{ type = " << literal(kind_name(node.kind));
      if (node.kind == Kind::image)
        output << ", resource = " << literal(node.image_resource)
               << ", width = " << node.image_width << ", height = " << node.image_height;
      else
        output << ", icon = " << literal(node.icon) << ", size = " << node.icon_size;
      if (!node.appearance.empty())
        output << ", " << appearance_key(node.kind) << " = " << literal(node.appearance);
      if (node.decorative) output << ", decorative = true";
      else output << ", accessible_name = " << label;
      if (node.flex != 0) output << ", flex = " << node.flex;
      output << " }";
      break;
    case Kind::rich_text:
      output << "{ type = \"rich_text\", accessible_name = " << label << ", spans = {";
      for (const auto& span : node.spans) {
        output << " { id = " << literal(span.id) << ", text = "
               << localized_lua(span.text, span_context(node.id) + ":" + span.id);
        if (!span.style.empty()) output << ", style = " << literal(span.style);
        if (!span.action.empty()) output << ", action = " << literal(span.action);
        output << " },";
      }
      output << " }";
      if (node.flex != 0) output << ", flex = " << node.flex;
      output << " }";
      break;
    case Kind::code_block:
      output << "{ type = \"code_block\", text = " << literal(node.value)
             << ", accessible_name = " << label << ", visible_lines = " << node.visible_lines;
      if (node.viewport_width != 0) output << ", viewport_width = " << node.viewport_width;
      if (node.flex != 0) output << ", flex = " << node.flex;
      output << " }";
      break;
    case Kind::progress_indicator:
      output << "{ type = \"progress_indicator\", accessible_name = " << label
             << ", binding = " << literal(progress_binding(node))
             << ", value = " << number_literal(node.progress_percent / 100.0);
      if (!node.appearance.empty()) output << ", shape = " << literal(node.appearance);
      if (node.indeterminate) output << ", indeterminate = true";
      if (node.flex != 0) output << ", flex = " << node.flex;
      output << " }";
      break;
    case Kind::markdown:
      if (!top_level) output << "{ type = \"column\", spacing = 12, children = { ";
      output << "{ type = \"label\", text = " << label << " }, "
             << "{ type = \"slot\", id = " << literal(slot_id(node.id)) << " }";
      if (!top_level) output << " } }";
      break;
    case Kind::slot:
      output << "{ type = \"slot\", id = " << literal(node.value) << ", flex = 1 }";
      break;
    case Kind::text_field:
      output << "{ type = \"column\", spacing = 4, children = {"
             << " { type = \"label\", text = " << label << " },"
             << " { type = \"text_field\", binding = " << literal(binding_id(node.id))
             << ", value = " << literal(node.value)
             << ", accessible_name = " << label << " } } }";
      break;
    case Kind::search_field:
    case Kind::password_field:
      output << "{ type = \"column\", spacing = 4, children = {"
             << " { type = \"label\", text = " << label << " },"
             << " { type = " << literal(kind_name(node.kind)) << ", binding = " << literal(binding_id(node.id))
             << ", accessible_name = " << label << ", max_bytes = " << node.max_bytes;
      if (node.kind == Kind::search_field) output << ", value = " << literal(node.value);
      if (!node.placeholder.empty())
        output << ", placeholder = " << localized_lua(node.placeholder, placeholder_context(node.id));
      if (!node.action.empty()) output << ", submit_action = " << literal(node.action);
      output << " } } }";
      break;
    case Kind::text_area:
      output << "{ type = \"column\", spacing = 4, children = {"
             << " { type = \"label\", text = " << label << " },"
             << " { type = \"text_area\", binding = " << literal(binding_id(node.id))
             << ", value = " << literal(node.value) << ", accessible_name = " << label
             << ", max_bytes = " << node.max_bytes << ", visible_lines = " << node.visible_lines;
      if (!node.placeholder.empty())
        output << ", placeholder = " << localized_lua(node.placeholder, placeholder_context(node.id));
      output << " } } }";
      break;
    case Kind::validated_text: {
      const auto binding = literal(binding_id(node.id));
      output << "{ type = \"form_field\", label = " << label << ", binding = " << binding
             << ", rules = { { type = \"required\", message = { message = "
             << literal(node.required_message) << ", context = "
             << literal("Designer validation " + std::to_string(node.id)) << " } } },"
             << " children = { { type = \"text_field\", accessible_name = " << label
             << ", binding = " << binding << ", value = " << literal(node.value) << " } } }";
      break;
    }
    case Kind::slider:
    case Kind::number_stepper: {
      const auto& range = node.numeric;
      output << "{ type = " << literal(kind_name(node.kind)) << ", text = " << label
             << ", binding = " << literal(numeric_binding(node)) << ", min = " << number_literal(range.minimum)
             << ", max = " << number_literal(range.maximum) << ", step = " << number_literal(range.step)
             << ", value = " << number_literal(range.initial) << " }";
      break;
    }
    case Kind::navigation_drawer:
      output << "{ type = \"navigation_drawer\", accessible_name = " << label
             << ", value = " << node.selection.initial;
      if (node.selection.compact) output << ", compact = true";
      if (node.flex != 0) output << ", flex = " << node.flex;
      output << ", options = {";
      for (const auto& option : node.selection.options) {
        output << " { label = " << localized_lua(option.label, option_context(node.id, option.value))
               << ", value = " << option.value << ", action = " << literal("route." + option.route);
        if (!option.icon.empty()) output << ", icon = " << literal(option.icon);
        output << " },";
      }
      output << " } }";
      break;
    case Kind::dropdown:
    case Kind::radio_group:
    case Kind::list_box:
    case Kind::button_group:
      output << "{ type = \"column\", spacing = 4";
      if (node.flex != 0) output << ", flex = " << node.flex;
      output << ", children = {"
             << " { type = \"label\", text = " << label << " },"
             << " { type = " << literal(kind_name(node.kind));
      if (node.kind == Kind::dropdown) output << ", placeholder = " << label;
      if (node.kind == Kind::radio_group || node.kind == Kind::list_box)
        output << ", spacing = " << node.spacing;
      if (node.flex != 0) output << ", flex = " << node.flex;
      output << ", accessible_name = " << label
             << ", binding = " << literal(binding_id(node.id)) << ", value = " << node.selection.initial
             << ", options = {";
      for (const auto& option : node.selection.options) {
        output << " { label = " << localized_lua(option.label, option_context(node.id, option.value))
               << ", value = " << option.value;
        if (!option.icon.empty()) output << ", icon = " << literal(option.icon);
        output << " },";
      }
      output << " } } } }";
      break;
    case Kind::toggle:
    case Kind::checkbox:
    case Kind::toggle_icon_button:
    case Kind::filter_chip:
      output << "{ type = " << literal(kind_name(node.kind)) << ", text = " << label << ", binding = "
             << literal(binding_id(node.id)) << ", checked = "
             << (node.checked ? "true" : "false");
      if (supports_icon(node.kind)) output << ", icon = " << literal(node.icon);
      if (node.hide_selection_indicator) output << ", show_selection_indicator = false";
      if (node.flex != 0 && (supports_icon(node.kind) || node.kind == Kind::filter_chip))
        output << ", flex = " << node.flex;
      write_lua_attachments(output, node);
      output << " }";
      break;
    case Kind::button:
    case Kind::split_button:
    case Kind::assist_chip:
    case Kind::suggestion_chip:
    case Kind::input_chip:
    case Kind::icon_button:
    case Kind::fab:
    case Kind::extended_fab:
      output << "{ type = " << literal(kind_name(node.kind)) << ", text = " << label << ", action = "
             << literal(node.action);
      if (node.kind == Kind::button && containing_repeat(document, node))
        output << ", arguments = { item_key = { key = true } }";
      if (node.kind == Kind::split_button) output << ", secondary_action = " << literal(node.secondary_action);
      if (!node.icon.empty()) output << ", icon = " << literal(node.icon);
      if (!node.appearance.empty()) output << ", " << appearance_key(node.kind) << " = " << literal(node.appearance);
      if (node.flex != 0) output << ", flex = " << node.flex;
      write_lua_attachments(output, node);
      output << " }";
      break;
    default: break;
  }
}

void write_cpp_view(SourceOutput& output, const Document& document, std::string_view function,
                    bool page_bindings, bool progress_indicators, bool paged_widgets,
                    bool date_time_pickers, bool images, bool tables, bool repeats) {
  output << "\n// The caller owns the resulting root and may attach it to its view hierarchy.\n"
         << "inline plainroot_ui_widget* " << function
         << "(plainroot_ui_context* context, Host& host) {\n";
  if (page_bindings) output << "  host.page_count = 0;\n";
  if (progress_indicators) output << "  host.progress_count = 0;\n";
  if (paged_widgets) output << "  host.paged_count = 0;\n";
  if (date_time_pickers) output << "  host.picker_count = 0;\n";
  if (images) output << "  host.image_count = 0;\n";
  if (tables) output << "  host.table_count = 0;\n";
  if (repeats) output << "  if (host.repeat_count != 0) return nullptr;\n";
  output << "  auto* root = plainroot_ui_box_create_v1(context, "
         << "PLAINROOT_UI_AXIS_VERTICAL, " << document.root_spacing << ".0F, 1.0F);\n"
         << cpp_helpers;
  const bool carousel = std::ranges::any_of(document.nodes, [](const Node& node) { return node.kind == Kind::carousel; });
  output << (carousel ? cpp_carousel_append : cpp_append) << cpp_append_cleanup;
  if (has_menu(document)) output << cpp_menu_helpers;
  if (page_bindings)
    output << R"cpp(  decltype(host.page_bindings) pending_pages{};
  std::size_t page_count = 0;
  [[maybe_unused]] const auto record_page = [&](plainroot_ui_widget* widget, std::string_view name, bool crossfade) {
    pending_pages[page_count++] = {widget, name, crossfade};
  };
)cpp";
  if (has_progress_indicators(document))
    output << R"cpp(  decltype(host.progress_indicators) pending_progress{};
  std::size_t progress_count = 0;
  const auto record_progress = [&](plainroot_ui_widget* widget, std::string_view name) {
    pending_progress[progress_count++] = {widget, name};
  };
)cpp";
  if (has_paged_widgets(document))
    output << R"cpp(  decltype(host.paged_widgets) pending_paged{};
  std::size_t paged_count = 0;
  const auto record_paged = [&](plainroot_ui_widget* widget, std::string_view name) {
    pending_paged[paged_count++] = {widget, name};
  };
)cpp";
  if (has_date_time_pickers(document))
    output << R"cpp(  decltype(host.date_time_pickers) pending_pickers{};
  std::size_t picker_count = 0;
  const auto record_picker = [&](plainroot_ui_widget* widget, std::string_view name) {
    pending_pickers[picker_count++] = {widget, name};
  };
)cpp";
  if (has_images(document))
    output << R"cpp(  decltype(host.images) pending_images{};
  std::size_t image_count = 0;
  const auto record_image = [&](plainroot_ui_widget* widget, std::string_view resource) {
    pending_images[image_count++] = {widget, resource};
  };
)cpp";
  if (has_tables(document))
    output << R"cpp(  decltype(host.tables) pending_tables{};
  std::size_t table_count = 0;
  const auto record_table = [&](plainroot_ui_widget* widget, std::string_view id, std::string_view collection,
      std::uint32_t key_type, const plainroot_toolkit_model_field_definition_v1* fields, std::uint32_t count) {
    pending_tables[table_count++] = {widget, id, collection, key_type, fields, count};
  };
)cpp";
  if (has_repeats(document))
    output << "  decltype(host.repeats) pending_repeats{};\n  std::size_t repeat_count = 0;\n";
  if (std::ranges::any_of(document.nodes, [](const Node& node) {
        return node.kind == Kind::form_field && !node.required_message.empty();
      }))
    output << R"cpp(  const auto record_form_rule = [&](plainroot_ui_widget* form, plainroot_ui_widget* input,
                                    std::string_view message, std::string_view message_context) {
    host.required_fields[host.field_count++] = {input, form, message, message_context};
  };
)cpp";
  if (std::ranges::any_of(document.nodes, needs_copy_translate))
    output << R"cpp(  const auto copy_translate = [&translate](std::string_view value, std::string_view message_context) {
    return std::string(translate(value, message_context));
  };
)cpp";
  const bool rich_text = std::ranges::any_of(document.nodes, [](const Node& node) {
    return node.kind == Kind::rich_text;
  });
  if (rich_text || std::ranges::any_of(document.nodes, [](const Node& node) {
        return node.kind == Kind::link;
      }))
    output << R"cpp(  const plainroot_ui_link_activated_fn link_action = [](void* data, const char* action, std::uint32_t size) {
    auto& owner = *static_cast<Host*>(data);
    if (owner.action) owner.action(owner.data, {action, size});
  };
)cpp";
  if (rich_text)
    output << R"cpp(  const auto append_rich_span = [&](plainroot_ui_widget* widget, std::string_view id,
      std::string_view context, std::string_view message, std::uint32_t style, std::string_view action) {
    const auto text = copy_translate(message, std::string(context) + ":" + std::string(id));
    return plainroot_ui_rich_text_append_v1(widget, text.data(), length(text), PLAINROOT_UI_COLOR_ON_SURFACE_V3, style,
        action.data(), length(action), action.empty() ? nullptr : link_action, &host);
  };
)cpp";
  for (const auto* node : children_of(document, 0)) write_cpp_node(output, document, *node, "root");
  if (page_bindings)
    output << "  host.page_bindings = pending_pages;\n  host.page_count = page_count;\n";
  if (has_progress_indicators(document))
    output << "  host.progress_indicators = pending_progress;\n  host.progress_count = progress_count;\n";
  if (has_paged_widgets(document))
    output << "  host.paged_widgets = pending_paged;\n  host.paged_count = paged_count;\n";
  if (has_date_time_pickers(document))
    output << "  host.date_time_pickers = pending_pickers;\n  host.picker_count = picker_count;\n";
  if (has_images(document))
    output << "  host.images = pending_images;\n  host.image_count = image_count;\n";
  if (has_tables(document))
    output << "  host.tables = pending_tables;\n  host.table_count = table_count;\n";
  if (has_repeats(document))
    output << "  host.repeats = std::move(pending_repeats);\n  host.repeat_count = repeat_count;\n";
  output << "  return root;\n}\n";
}

void finish_cpp(std::ostringstream& output) {
  output << "\n}  // namespace PLAINROOT_GENERATED_VIEW_NAMESPACE\n\n"
         << "#ifdef PLAINROOT_GENERATED_VIEW_DEFAULT_NAMESPACE\n"
         << "#undef PLAINROOT_GENERATED_VIEW_DEFAULT_NAMESPACE\n"
         << "#undef PLAINROOT_GENERATED_VIEW_NAMESPACE\n#endif\n";
}

std::string write_lua_view(const Document& document, std::vector<NodeSourceRange>* ranges = nullptr,
                           std::string_view navigation = {}) {
  SourceOutput output(ranges);
  const auto children = children_of(document, 0);
  output << "-- Generated by Plainroot Designer. Edit the design document to regenerate.\n"
         << "return {\n  api_version = 1,\n" << navigation << "  root = {\n"
         << "    type = \"column\", spacing = " << document.root_spacing;
  if (std::ranges::any_of(children, [](const Node* node) { return node->flex > 0; }))
    output << ", flex = 1";
  output << ",\n    children = {\n";
  for (const auto* node : children) {
    output << "      -- Widget " << node->id << "\n      ";
    write_lua_node(output, document, *node, true);
    output << ",\n";
  }
  output << "    },\n  },\n}\n";
  return std::move(output).str();
}

std::string write_lua_navigation(const ApplicationDesign& application) {
  const auto start = std::ranges::find(application.views, application.initial_route, &ApplicationView::id);
  std::ostringstream output;
  output << "  navigation = {\n"
         << "    application_title = " << localized_lua(application.name, "Application name") << ",\n"
         << "    open_navigation = " << localized_lua("Open navigation", "Designer navigation") << ",\n"
         << "    close_navigation = " << localized_lua("Close navigation", "Designer navigation") << ",\n"
         << "    start_destination = " << literal(start->tab_group.empty() ? start->id : start->tab_group) << ",\n"
         << "    destinations = {\n";
  for (std::size_t index = 0; index < application.views.size(); ++index) {
    const auto& view = application.views[index];
    if (view.role != ViewRole::page || !view.tab_group.empty()) continue;
    output << "      { id = " << index + 1 << ", route_id = " << literal(view.id)
           << ", label = " << localized_lua(view.title, "Designer view " + view.id);
    if (!view.destination_icon.empty()) output << ", icon = " << literal(view.destination_icon);
    if (!std::ranges::contains(application.views, view.id, &ApplicationView::tab_group)) {
      output << ", page = " << literal(view.id) << " },\n";
      continue;
    }
    output << ", tabs = {\n";
    const auto write_tab = [&](const ApplicationView& tab) {
      output << "        { page = " << literal(tab.id) << ", label = "
             << localized_lua(tab.title, "Designer view " + tab.id) << " },\n";
    };
    write_tab(view);
    for (const auto& tab : application.views)
      if (tab.tab_group == view.id) write_tab(tab);
    output << "      } },\n";
  }
  output << "    },\n  },\n";
  return std::move(output).str();
}

}  // namespace

const NodeSourceRange* find_source_node(std::span<const NodeSourceRange> ranges,
                                       std::size_t anchor, std::size_t cursor) {
  const auto [begin, end] = std::minmax(anchor, cursor);
  const NodeSourceRange* best = nullptr;
  for (const auto& range : ranges) {
    if (range.begin <= begin && begin < range.end && end <= range.end &&
        (!best || range.end - range.begin < best->end - best->begin))
      best = &range;
  }
  return best;
}

std::optional<ViewSources> generate_views(const Document& document) {
  if (!encode_document(document)) return std::nullopt;
  ViewSources sources;
  SourceOutput cpp(&sources.cpp_ranges);
  const bool page_bindings = has_page_bindings(document);
  const bool progress_indicators = has_progress_indicators(document);
  const bool paged_widgets = has_paged_widgets(document);
  const bool date_time_pickers = has_date_time_pickers(document);
  const bool images = has_images(document);
  const bool tables = has_tables(document);
  const bool repeats = has_repeats(document);
  write_cpp_header(cpp, needs_content_header(document), page_bindings, progress_indicators,
      std::ranges::any_of(document.nodes, needs_copy_translate), paged_widgets, date_time_pickers, images, tables, repeats,
      has_app_bar(document), has_menu(document));
  write_cpp_view(cpp, document, "create", page_bindings, progress_indicators, paged_widgets,
                 date_time_pickers, images, tables, repeats);
  finish_cpp(cpp);
  sources.cpp = std::move(cpp).str();
  sources.lua = write_lua_view(document, &sources.lua_ranges);
  trim_source_ranges(sources.cpp, sources.cpp_ranges);
  trim_source_ranges(sources.lua, sources.lua_ranges);
  return sources;
}

std::optional<ApplicationBundle> generate_application(const ApplicationDesign& application) {
  if (!encode_application(application)) return std::nullopt;
  ApplicationBundle files;
  std::set<std::pair<std::string, std::string>> messages;
  const auto add_message = [&](std::string context, std::string message) {
    if (!message.empty()) messages.emplace(std::move(context), std::move(message));
  };
  add_message("Application name", application.name);
  add_message("Application summary", application.summary);
  const auto& about = application.about;
  const std::string_view about_title = about.title.empty() ? std::string_view{"About"} : about.title;
  constexpr std::string_view about_context = "Application about";
  constexpr std::string_view credit_context = "Application credit role";
  const std::array<std::pair<std::string_view, std::string_view>, 4> about_labels{{
      {"title", about_title}, {"version_label", "Version"}, {"credits_heading", "Credits"}, {"close_label", "Close"}}};
  for (const auto& [field, message] : about_labels) add_message(std::string(about_context), std::string(message));
  for (const auto& credit : about.credits) add_message(std::string(credit_context), credit.role);
  const bool authored_navigation = std::ranges::any_of(application.views, [](const auto& view) {
    return !view.destination_icon.empty() || !view.tab_group.empty();
  });
  if (authored_navigation) {
    add_message("Designer navigation", "Open navigation");
    add_message("Designer navigation", "Close navigation");
  }

  SourceOutput cpp;
  std::ostringstream views;
  std::ostringstream routes;
  std::ostringstream forms;
  std::ostringstream host_views;
  struct CollectionSchema {
    std::string key_type;
    CollectionFields fields;
  };
  std::map<std::string, CollectionSchema> models;
  const bool page_bindings = std::ranges::any_of(application.views,
      [](const ApplicationView& view) { return has_page_bindings(view.document); });
  const bool progress_indicators = std::ranges::any_of(application.views,
      [](const ApplicationView& view) { return has_progress_indicators(view.document); });
  const bool copies_translations = std::ranges::any_of(application.views,
      [](const ApplicationView& view) { return std::ranges::any_of(view.document.nodes, needs_copy_translate); });
  const bool paged_widgets = std::ranges::any_of(application.views,
      [](const ApplicationView& view) { return has_paged_widgets(view.document); });
  const bool date_time_pickers = std::ranges::any_of(application.views,
      [](const ApplicationView& view) { return has_date_time_pickers(view.document); });
  const bool images = std::ranges::any_of(application.views,
      [](const ApplicationView& view) { return has_images(view.document); });
  const bool tables = std::ranges::any_of(application.views,
      [](const ApplicationView& view) { return has_tables(view.document); });
  const bool repeats = std::ranges::any_of(application.views,
      [](const ApplicationView& view) { return has_repeats(view.document); });
  write_cpp_header(cpp, std::ranges::any_of(application.views,
      [](const ApplicationView& view) { return needs_content_header(view.document); }), page_bindings,
      progress_indicators, copies_translations, paged_widgets, date_time_pickers, images, tables, repeats,
      std::ranges::any_of(application.views, [](const auto& view) { return has_app_bar(view.document); }),
      std::ranges::any_of(application.views, [](const auto& view) { return has_menu(view.document); }));
  std::size_t view_count = 0;
  for (const auto& view : application.views) {
    if (view.role == ViewRole::partial) continue;
    const auto document = expand_view(application, view);
    if (!document) return std::nullopt;
    const auto resource = "view_" + view.id + ".ui.lua";
    const auto context = "Designer view " + view.id;
    ++view_count;
    write_cpp_view(cpp, *document, "create_" + view.id, page_bindings, progress_indicators, paged_widgets,
                   date_time_pickers, images, tables, repeats);
    const auto navigation = authored_navigation && view.id == application.initial_route
        ? write_lua_navigation(application) : std::string{};
    files.emplace(resource, write_lua_view(*document, nullptr, navigation));
    add_message(context, view.title);
    std::vector<std::string> form_fields;
    for (const auto& node : document->nodes) {
      if (node.kind == Kind::paragraph) add_message(paragraph_context(node.id), node.value);
      else if (has_layout_name(node.kind) || node.kind == Kind::app_bar || is_menu_container(node.kind))
        add_message(message_context(node.id), node.label);
      else if (!is_layout(node.kind) && node.kind != Kind::slot && node.kind != Kind::divider &&
               node.kind != Kind::menu_separator && !node.decorative &&
               (node.model_field.empty() || node.kind == Kind::row_selection))
        add_message(message_context(node.id), node.label);
      if (is_paged_widget(node.kind)) {
        add_message(attachment_context(node.id, "previous button"), node.previous_label);
        add_message(attachment_context(node.id, "next button"), node.next_label);
      }
      if (node.kind == Kind::time_picker)
        for (const auto& property : time_picker_labels)
          add_message(attachment_context(node.id, property.key), node.picker.*property.value);
      for (const auto& span : node.spans)
        add_message(span_context(node.id) + ":" + span.id, span.text);
      for (const auto& column : node.table.columns)
        add_message(attachment_context(node.id, "table column") + ":" + column.field, column.header);
      if (node.kind == Kind::table || node.kind == Kind::repeat) {
        const bool table = node.kind == Kind::table;
        const auto& name = table ? node.table.collection : node.repeat.collection;
        const auto& key = table ? node.table.key_type : node.repeat.key_type;
        auto& model = models[name];
        if (model.key_type.empty()) model.key_type = key;
        if (model.key_type != key || models.size() > 16) return std::nullopt;
        CollectionFields projection;
        if (table) {
          for (const auto& column : node.table.columns) projection.emplace(column.field, "text");
        } else {
          projection = *repeat_fields(*document, node.id);
        }
        for (const auto& [name, type] : projection) {
          const auto [field, inserted] = model.fields.try_emplace(name, type);
          if (!inserted && field->second != type) return std::nullopt;
        }
        if (model.fields.size() > maximum_table_columns) return std::nullopt;
      }
      if (has_placeholder(node.kind))
        add_message(placeholder_context(node.id), node.placeholder);
      if (!node.tooltip.text.empty()) add_message(attachment_context(node.id, "tooltip"), node.tooltip.text);
      if (!node.tooltip.supporting_text.empty())
        add_message(attachment_context(node.id, "tooltip details"), node.tooltip.supporting_text);
      if (!node.badge.description.empty())
        add_message(attachment_context(node.id, "badge description"), node.badge.description);
      if (!node.badge.label.empty()) add_message(attachment_context(node.id, "badge label"), node.badge.label);
      if (has_selection_options(node.kind))
        for (const auto& option : node.selection.options)
          add_message(option_context(node.id, option.value), option.label);
      if (node.kind == Kind::validated_text) {
        add_message("Designer validation " + std::to_string(node.id), node.required_message);
        form_fields.push_back(binding_id(node.id));
      } else if (node.kind == Kind::form_field) {
        if (!node.form_description.empty())
          add_message(attachment_context(node.id, "supporting text"), node.form_description);
        if (!node.required_message.empty()) add_message("Designer validation " + std::to_string(node.id), node.required_message);
        form_fields.push_back(binding_id(children_of(*document, node.id).front()->id));
      }
    }
    views << "    [" << literal(view.id) << "] = " << literal(resource) << ",\n";
    if (view.role == ViewRole::page)
      routes << "    { id = " << literal(view.id) << ", window = \"main\", view = "
             << literal(view.id) << " },\n";
    if (!form_fields.empty()) {
      forms << "    { id = " << literal(view.id) << ", view = " << literal(view.id) << ", fields = {";
      for (const auto& binding : form_fields) forms << ' ' << literal(binding) << ',';
      forms << " } },\n";
    }
    host_views << "    { id = " << literal(view.id)
               << ", title = " << localized_lua(view.title, context)
               << ", dialog = " << (view.role == ViewRole::dialog ? "true" : "false");
    if (!view.destination_icon.empty()) host_views << ", icon = " << literal(view.destination_icon);
    if (!view.tab_group.empty()) host_views << ", tab_group = " << literal(view.tab_group);
    const auto& dialog = view.dialog;
    if (dialog.presentation != DialogPresentation::host) {
      host_views << ", presentation = " << literal(dialog_presentation_name(dialog.presentation));
      if (dialog.presentation == DialogPresentation::confirmation) {
        const auto context = "Designer dialog " + view.id;
        add_message(context + " message", dialog.message);
        add_message(context + " confirm", dialog.confirm_label);
        add_message(context + " cancel", dialog.cancel_label);
        host_views << ", message = " << localized_lua(dialog.message, context + " message")
                   << ", confirm_label = " << localized_lua(dialog.confirm_label, context + " confirm")
                   << ", confirm_action = " << literal(dialog.confirm_action)
                   << ", cancel_label = " << localized_lua(dialog.cancel_label, context + " cancel")
                   << ", cancel_action = " << literal(dialog.cancel_action);
      }
    }
    host_views << " },\n";
  }

  cpp << "\nstruct DialogPresentation {\n"
      << "  std::string_view kind{}, message{}, confirm_label{}, confirm_action{}, cancel_label{}, cancel_action{};\n};\n"
      << "\nstruct ApplicationView {\n"
      << "  std::string_view id, title, context;\n"
      << "  bool dialog;\n"
      << "  plainroot_ui_widget* (*create)(plainroot_ui_context*, Host&);\n"
      << "  std::uint32_t destination_icon = 0;\n  std::string_view tab_group{};\n"
      << "  DialogPresentation presentation{};\n};\n"
      << "inline constexpr std::array<ApplicationView, " << view_count << "> views{{\n";
  for (const auto& view : application.views) {
    if (view.role == ViewRole::partial) continue;
    cpp << "  {" << literal(view.id) << ", " << literal(view.title) << ", "
        << literal("Designer view " + view.id) << ", "
        << (view.role == ViewRole::dialog ? "true" : "false") << ", create_" << view.id;
    const auto& dialog = view.dialog;
    if (!view.destination_icon.empty() || !view.tab_group.empty() || dialog.presentation != DialogPresentation::host)
      cpp << ", " << bundled_icon_id(view.destination_icon) << ", " << literal(view.tab_group);
    if (dialog.presentation != DialogPresentation::host) {
      cpp << ", {" << literal(dialog_presentation_name(dialog.presentation));
      if (dialog.presentation == DialogPresentation::confirmation)
        cpp << ", " << literal(dialog.message) << ", " << literal(dialog.confirm_label) << ", "
            << literal(dialog.confirm_action) << ", " << literal(dialog.cancel_label) << ", " << literal(dialog.cancel_action);
      cpp << "}";
    }
    cpp << "},\n";
  }
  cpp << "}};\n\nstruct Shortcut { std::string_view scope, command, chord; };\n"
      << "inline constexpr std::array<Shortcut, " << application.shortcuts.size() << "> shortcuts{{\n";
  std::ostringstream shortcut_data;
  for (const auto& shortcut : application.shortcuts) {
    cpp << "  {" << literal(shortcut.scope) << ", " << literal(shortcut.command) << ", "
        << literal(shortcut.chord) << "},\n";
    shortcut_data << "    { scope = " << literal(shortcut.scope) << ", command = "
                  << literal(shortcut.command) << ", chord = " << literal(shortcut.chord) << " },\n";
  }
  cpp << "}};\n\ninline constexpr std::string_view application_id = " << literal(application.id)
      << ";\ninline constexpr std::string_view application_name = " << literal(application.name)
      << ";\ninline constexpr std::string_view application_version = " << literal(application.version)
      << ";\ninline constexpr std::string_view application_summary = " << literal(application.summary)
      << ";\ninline constexpr std::string_view initial_route = " << literal(application.initial_route)
      << ";\n\nstruct AboutLabels {\n";
  for (const auto& [field, message] : about_labels) cpp << "  std::string_view " << field << ";\n";
  cpp << "};\ninline constexpr AboutLabels about_labels{\n";
  for (const auto& [field, message] : about_labels) cpp << "  " << literal(message) << ",\n";
  cpp << "};\ninline constexpr std::string_view about_context = " << literal(about_context)
      << ";\ninline constexpr std::string_view about_logo_resource = " << literal(about.logo_resource)
      << ";\ninline constexpr std::string_view about_credit_context = " << literal(credit_context)
      << ";\nstruct AboutCredit { std::string_view role, name; };\n"
      << "inline constexpr std::array<AboutCredit, " << about.credits.size() << "> about_credits{{\n";
  for (const auto& credit : about.credits)
    cpp << "  {" << literal(credit.role) << ", " << literal(credit.name) << "},\n";
  cpp << "}};\n";
  finish_cpp(cpp);
  files.emplace("application.hpp", std::move(cpp).str());

  std::ostringstream manifest;
  manifest << "-- Generated by Plainroot Designer. Native host owns application behavior.\n"
           << "return {\n  manifest_version = 1,\n  identity = { id = " << literal(application.id)
           << ", name = " << localized_lua(application.name, "Application name")
           << ", version = " << literal(application.version) << " },\n"
           << "  resources = { views = {\n" << views.str() << "  } },\n"
           << "  windows = { { id = \"main\", title = " << localized_lua(application.name, "Application name")
           << ", initial_route = " << literal(application.initial_route) << " } },\n"
           << "  routes = {\n" << routes.str() << "  },\n"
           << "  models = {";
  if (!models.empty()) {
    manifest << "\n";
    for (const auto& [id, model] : models) {
      manifest << "    { id = " << literal(id) << ", key_type = " << literal(model.key_type)
               << ", maximum_items = 256, fields = {";
      for (const auto& [name, type] : model.fields)
        manifest << " { id = " << literal(name) << ", type = " << literal(type) << " },";
      manifest << " } },\n";
    }
    manifest << "  ";
  }
  manifest << "},\n  forms = {\n" << forms.str() << "  },\n"
           << "  required_capabilities = {},\n}\n";
  files.emplace("application.lua", std::move(manifest).str());

  std::ostringstream host;
  host << "-- Generated by Plainroot Designer. This file supplements the application manifest.\n"
       << "return {\n  summary = " << localized_lua(application.summary, "Application summary")
       << ",\n  about = {\n";
  for (const auto& [field, message] : about_labels)
    host << "    " << field << " = " << localized_lua(message, about_context) << ",\n";
  host << "    logo_resource = " << literal(about.logo_resource) << ",\n    credits = {\n";
  for (const auto& credit : about.credits)
    host << "      { role = " << localized_lua(credit.role, credit_context) << ", name = " << literal(credit.name) << " },\n";
  host << "    },\n  },\n  views = {\n" << host_views.str()
       << "  },\n  shortcuts = {\n" << shortcut_data.str() << "  },\n}\n";
  files.emplace("host.lua", std::move(host).str());

  std::ostringstream pot;
  pot << "msgid \"\"\nmsgstr \"\"\n\"Content-Type: text/plain; charset=UTF-8\\n\"\n"
      << "\"Content-Transfer-Encoding: 8bit\\n\"\n";
  for (const auto& [context, message] : messages)
    pot << "\nmsgctxt " << literal(context) << "\nmsgid " << literal(message) << "\nmsgstr \"\"\n";
  files.emplace("messages.pot", std::move(pot).str());
  return files;
}

}  // namespace plainroot::designer
