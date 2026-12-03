#include "cpp_import.hpp"

#ifdef DESIGNER_WITH_CPP_IMPORT

#include "cpp_view_reader.hpp"

#include <chrono>
#include <memory>

extern "C" const TSLanguage* tree_sitter_cpp(void);

namespace plainroot::designer {
namespace {

using namespace cpp;
using Clock = std::chrono::steady_clock;
using Tree = std::unique_ptr<TSTree, decltype(&ts_tree_delete)>;

Tree parse(std::string_view bytes) {
  const std::unique_ptr<TSParser, decltype(&ts_parser_delete)> parser(ts_parser_new(), ts_parser_delete);
  if (!parser || !ts_parser_set_language(parser.get(), tree_sitter_cpp()) ||
      bytes.empty() || bytes.size() > maximum_document_bytes) return {nullptr, ts_tree_delete};
  auto deadline = Clock::now() + std::chrono::milliseconds(500);
  TSInput input{};
  input.payload = &bytes;
  input.encoding = TSInputEncodingUTF8;
  input.read = [](void* data, uint32_t offset, TSPoint, uint32_t* count) -> const char* {
    const auto source = *static_cast<std::string_view*>(data);
    *count = offset < source.size() ? static_cast<uint32_t>(source.size() - offset) : 0;
    return *count ? source.data() + offset : nullptr;
  };
  TSParseOptions options{};
  options.payload = &deadline;
  options.progress_callback = [](TSParseState* state) {
    return Clock::now() >= *static_cast<Clock::time_point*>(state->payload);
  };
  return {ts_parser_parse_with_options(parser.get(), nullptr, input, options), ts_tree_delete};
}

bool bounded(TSNode root) {
  auto cursor = ts_tree_cursor_new(root);
  std::size_t remaining = 100000;
  std::size_t depth = 0;
  while (--remaining && depth <= 128) {
    if (ts_tree_cursor_goto_first_child(&cursor)) {
      ++depth;
      continue;
    }
    while (!ts_tree_cursor_goto_next_sibling(&cursor)) {
      if (!ts_tree_cursor_goto_parent(&cursor)) {
        ts_tree_cursor_delete(&cursor);
        return true;
      }
      --depth;
    }
  }
  ts_tree_cursor_delete(&cursor);
  return false;
}

void functions(TSNode scope, std::vector<TSNode>& result) {
  for (const auto node : children(scope)) {
    if (is(node, "function_definition")) result.push_back(node);
    else if (is(node, "namespace_definition")) functions(field(node, "body"), result);
    else if (is(node, "linkage_specification")) functions(field(node, "body"), result);
  }
}

std::string function_name(std::string_view source, TSNode function) {
  return reference(source, declarator_name(field(function, "declarator")));
}

bool known_add_child(std::string_view source, TSNode function) {
  if (function_name(source, function) != "add_child") return false;
  const auto parameters = children(field(field(function, "declarator"), "parameters"));
  if (parameters.size() != 2) return false;
  const auto parent = reference(source, declarator_name(field(parameters.front(), "declarator")));
  const auto child = reference(source, declarator_name(field(parameters.back(), "declarator")));
  if (parent.empty() || child.empty()) return false;
  const auto direct = "plainroot_ui_widget_add_child_v1(" + parent + "," + child + ")==PLAINROOT_UI_RESULT_OK";
  std::string body(text(source, field(function, "body")));
  std::erase_if(body, [](char byte) { return byte == ' ' || byte == '\n' || byte == '\r' || byte == '\t'; });
  return body == "{return" + direct + ";}" ||
      body == "{return" + parent + "!=nullptr&&" + child + "!=nullptr&&" + direct + ";}";
}

bool known_generated_append(std::string_view source, TSNode body) {
  for (const auto statement : children(body)) {
    if (!is(statement, "declaration")) continue;
    for (const auto declaration : children(statement)) {
      if (!is(declaration, "init_declarator") ||
          text(source, field(declaration, "declarator")) != "append") continue;
      const auto lambda = field(declaration, "value");
      if (!is(lambda, "lambda_expression")) return false;
      const auto statements = children(field(lambda, "body"));
      if (statements.empty() || !is(statements.front(), "if_statement")) return false;
      const auto first = statements.front();
      std::string check(text(source, first));
      std::erase_if(check, [](char byte) { return byte == ' ' || byte == '\n' || byte == '\r' || byte == '\t'; });
      return check == "if(child&&plainroot_ui_widget_add_child_v1(parent?parent:root,child)==PLAINROOT_UI_RESULT_OK)returntrue;" ||
          check == "if(child&&attach_child(parent?parent:root,child)==PLAINROOT_UI_RESULT_OK)returntrue;";
    }
  }
  return false;
}

}  // namespace

namespace cpp {
namespace {

bool native_constructor(std::string_view name) {
  return name == "plainroot_toolkit_model_table_create_v1" ||
      name == "plainroot_toolkit_app_bar_get_widget_v1" ||
      (name.starts_with("plainroot_ui_") && !name.starts_with("plainroot_ui_context_") &&
       name.contains("_create_v"));
}

}  // namespace

std::optional<ImportedView> Reader::read(TSNode body, std::string_view path) {
  compound(body);
  if (root_ == no_widget || invalid_ || widgets_[root_].parent != no_widget) return std::nullopt;
  ImportedView view{{}, {std::string(path), source_fingerprint(source_), {}, std::move(view_issues_)}};
  std::set<std::string> slots;
  if (!emit(view, root_, 0, 1, slots)) return std::nullopt;
  for (const auto item : dynamic_)
    if (!emit(view, item, 0, 1, slots)) return std::nullopt;
  if (!encode_document(view.design)) return std::nullopt;
  return view;
}

Binding Reader::binding(std::string_view name) const {
  for (auto current = scope_.rbegin(); current != scope_.rend(); ++current) {
    if (const auto found = current->find(name); found != current->end()) return found->second;
  }
  return {};
}

void Reader::issue(Widget& widget, Issue kind, SourceRange location, std::string_view property) {
  widget.issues.push_back({kind, location, std::string(property)});
}

std::size_t Reader::store(Widget value) {
  if (widgets_.size() >= 4 * maximum_nodes) {
    invalid_ = true;
    return no_widget;
  }
  widgets_.push_back(std::move(value));
  return widgets_.size() - 1;
}

void Reader::opaque(Widget& widget, std::string_view name, Issue reason) {
  const auto label = valid_label(name) && name.size() + 2 <= maximum_label_bytes
      ? "[" + std::string(name) + "]" : "[?]";
  issue(widget, reason, widget.source, name);
  widget.opaque = true;
  widget.node = {};
  widget.node.label = label;
}

std::size_t Reader::widget(TSNode expression) {
  const auto cached = binding(ref(expression)).widget;
  if (cached != no_widget) return cached;
  if (ts_node_is_null(expression) || bytes(expression) == "nullptr") return no_widget;
  Widget item{};
  item.source = range(expression);
  const auto name = call(expression);
  if (name == "plainroot_toolkit_model_repeat_get_root_v1") {
    opaque(item, "repeat", Issue::unsupported_widget);
  } else if (name == "plainroot_toolkit_app_bar_get_widget_v1") {
    opaque(item, "app_bar", Issue::unsupported_widget);
  } else if (native_constructor(name)) {
    const auto arguments = children(field(expression, "arguments"));
    if (generated_append_ && (name == "plainroot_ui_button_create_v1" || name == "plainroot_ui_icon_button_create_v1") &&
        arguments.size() >= 2 && bytes(arguments[arguments.size() - 2]) == "toggle_menu") {
      opaque(item, "menu_button", Issue::unsupported_widget);
    } else if (!known_widget(item, name, arguments)) {
      const std::string_view prefix = name.starts_with("plainroot_toolkit_model_")
          ? "plainroot_toolkit_model_" : "plainroot_ui_";
      const auto kind = std::string_view(name).substr(prefix.size(), name.rfind("_create_v") - prefix.size());
      opaque(item, kind, Issue::unsupported_widget);
    } else if (item.node.label.empty()) {
      item.node.label = kind_name(item.node.kind);
    }
  } else {
    opaque(item, name.empty() ? ref(expression) : name, Issue::unresolved_cpp);
  }
  return store(std::move(item));
}

void Reader::attach(std::size_t parent, TSNode child_expression, TSNode at) {
  if (parent == no_widget) {
    view_issues_.push_back({Issue::unresolved_cpp, range(at), "parent"});
    return;
  }
  if (has_selection_options(widgets_[parent].node.kind)) {
    attach_selection_option(widgets_[parent], child_expression, at);
    return;
  }
  if (widgets_[parent].opaque || !is_layout(widgets_[parent].node.kind)) {
    issue(widgets_[parent], Issue::unsupported_property, range(at), "children");
    return;
  }
  const auto child = widget(child_expression);
  if (child == no_widget) return;
  if (!accepts_child(widgets_[parent].node.kind, widgets_[child].node.kind)) {
    issue(widgets_[parent], Issue::unsupported_property, range(at), "child role");
    return;
  }
  if (widgets_[child].parent != no_widget || child == parent) {
    issue(widgets_[parent], Issue::unresolved_cpp, range(at), "repeated attachment");
    return;
  }
  widgets_[child].parent = parent;
  widgets_[parent].children.push_back(child);
}

bool Reader::direct_call(TSNode expression) {
  const auto name = call(expression);
  if (name.empty()) return false;
  const auto args = children(field(expression, "arguments"));
  const auto known = [&](std::size_t index) { return binding(ref(args[index])).widget; };
  if ((name == "plainroot_ui_widget_add_child_v1" || name == "plainroot_ui_carousel_add_slide_v1" ||
       (name == "add_child" && add_child_wrapper_)) &&
      args.size() == 2) {
    attach(known(0), args[1], expression);
  } else if (name == "append" && generated_append_ && (args.size() == 1 || args.size() == 2)) {
    if (bytes(args[0]) != "nullptr")
      attach(args.size() == 1 ? binding("root").widget : known(1), args.front(), expression);
  } else if (name == "plainroot_ui_context_set_root_v1" && args.size() == 2) {
    set_root(widget(args[1]));
  } else if ((name.starts_with("plainroot_ui_") || name == "host.slot" ||
              ((name == "record_page" || name == "record_progress" || name == "record_form_rule" ||
                name == "record_paged" || name == "record_picker" || name == "record_image" || name == "record_table" ||
                name == "append_rich_span") && generated_append_)) && !args.empty()) {
    if (name == "host.slot" && generated_append_ && args.size() == 3) mount_slot(known(2), args[1], expression);
    else property(name, known(0), args, expression);
  } else {
    return false;
  }
  return true;
}

void Reader::declare(TSNode statement) {
  for (const auto child : children(statement)) {
    if (!is(child, "init_declarator")) continue;
    const auto name = ref(declarator_name(field(child, "declarator")));
    const auto expression = field(child, "value");
    if (name.empty()) continue;
    const auto target = native_constructor(call(expression)) ? widget(expression) : no_widget;
    if (target == no_widget && call(expression).ends_with("_set_value_v1")) {
      const auto args = children(field(expression, "arguments"));
      if (args.size() == 2) {
        const auto selected = binding(ref(args.front())).widget;
        if (selected != no_widget && has_selection_options(widgets_[selected].node.kind))
          (void)direct_call(expression);
      }
    }
    const auto carousel = bytes(field(statement, "type")) == "plainroot_ui_carousel_options_v1"
        ? carousel_labels(expression) : std::nullopt;
    const auto type = bytes(field(statement, "type"));
    const bool picker = type == "plainroot_ui_date_picker_options_v1" ||
                        type == "plainroot_ui_time_picker_options_v1";
    const bool table_records = type == "plainroot_ui_table_column_v1" ||
                               type == "plainroot_toolkit_model_field_definition_v1";
    scope_.back()[name] = {target, literal(expression), carousel, picker ? expression : TSNode{},
                          type == "plainroot_core_time_of_day_v1" ? expression : TSNode{},
                          table_records ? expression : TSNode{}};
    if (target != no_widget && widgets_[target].node.kind == Kind::table) {
      const auto args = children(field(expression, "arguments"));
      const auto out_table = ref(field(args.back(), "argument"));
      if (bytes(args.back()).starts_with("&") && !out_table.empty())
        scope_.back()[out_table].widget = target;
    }
  }
}

void Reader::expression(TSNode value) {
  if (is(value, "assignment_expression") && bytes(field(value, "operator")) == "=") {
    const auto name = ref(field(value, "left"));
    const auto right = field(value, "right");
    if (!name.empty() && native_constructor(call(right)))
      scope_.back()[name] = {widget(right), {}};
    return;
  }
  if (is(value, "cast_expression")) value = field(value, "value");
  (void)direct_call(value);
}

bool Reader::dynamic_ui(TSNode node) const {
  const auto name = call(node);
  if (native_constructor(name) || name == "plainroot_ui_widget_add_child_v1" ||
      name == "plainroot_ui_context_set_root_v1" || name == "plainroot_ui_carousel_add_slide_v1" ||
      name == "add_child" || name == "append") return true;
  if (name.starts_with("plainroot_ui_") && name.contains("_set_")) {
    const auto arguments = children(field(node, "arguments"));
    if (!arguments.empty() && binding(ref(arguments.front())).widget != no_widget) return true;
  }
  if (is(node, "return_statement")) {
    const auto values = children(node);
    if (values.size() == 1 && binding(ref(values.front())).widget != no_widget) return true;
  }
  for (const auto child : children(node))
    if (dynamic_ui(child)) return true;
  return false;
}

void Reader::unresolved(TSNode at) {
  Widget value{};
  value.source = range(at);
  opaque(value, ts_node_type(at), Issue::dynamic_cpp);
  if (const auto index = store(std::move(value)); index != no_widget) dynamic_.push_back(index);
}

bool Reader::checked_failure(TSNode consequence) const {
  auto statements = is(consequence, "compound_statement") ? children(consequence) :
      std::vector<TSNode>{consequence};
  if (statements.empty() || !is(statements.back(), "return_statement")) return false;
  const auto values = children(statements.back());
  if (values.size() != 1 || (bytes(values.front()) != "nullptr" && bytes(values.front()) != "false"))
    return false;
  statements.pop_back();
  for (const auto statement : statements) {
    if (!dynamic_ui(statement)) continue;
    const auto expressions = children(statement);
    if (!generated_append_ || !is(statement, "expression_statement") || expressions.size() != 1)
      return false;
    auto cleanup = expressions.front();
    if (is(cleanup, "cast_expression") && bytes(field(cleanup, "type")) == "void")
      cleanup = field(cleanup, "value");
    const auto args = children(field(cleanup, "arguments"));
    if (call(cleanup) != "append" || args.size() != 1 || bytes(args.front()) != "nullptr")
      return false;
  }
  return true;
}

void Reader::guard(TSNode condition) {
  if (is(condition, "parenthesized_expression")) {
    auto arguments = children(condition);
    if (arguments.size() == 1) guard(arguments.front());
  } else if (is(condition, "binary_expression")) {
    const auto op = bytes(field(condition, "operator"));
    if (op == "||") {
      guard(field(condition, "left"));
      guard(field(condition, "right"));
    } else if (op == "!=" && bytes(field(condition, "right")) == "PLAINROOT_UI_RESULT_OK") {
      (void)direct_call(field(condition, "left"));
    } else if (dynamic_ui(condition)) unresolved(condition);
  } else if (is(condition, "unary_expression") && bytes(field(condition, "operator")) == "!") {
    (void)direct_call(field(condition, "argument"));
  } else if (dynamic_ui(condition)) unresolved(condition);
}

void Reader::conditional(TSNode statement) {
  const auto condition = field(field(statement, "condition"), "value");
  const auto consequence = field(statement, "consequence");
  if (ts_node_is_null(field(statement, "alternative")) && checked_failure(consequence)) {
    guard(condition);
  } else if (generated_append_ && bytes(condition) == "host.slot" &&
             is(consequence, "expression_statement")) {
    const auto expressions = children(consequence);
    if (expressions.size() == 1 && call(expressions.front()) == "host.slot") (void)direct_call(expressions.front());
  } else if (dynamic_ui(statement)) {
    unresolved(statement);
  }
}

void Reader::set_root(std::size_t value) {
  if (value == no_widget) return;
  if (root_ != no_widget && root_ != value) {
    invalid_ = true;
    return;
  }
  root_ = value;
}

void Reader::compound(TSNode body) {
  scope_.emplace_back();
  for (const auto statement : children(body)) {
    if (invalid_) break;
    const auto kind = std::string_view(ts_node_type(statement));
    if (kind == "declaration") declare(statement);
    else if (kind == "compound_statement") compound(statement);
    else if (kind == "if_statement") conditional(statement);
    else if (kind == "expression_statement") {
      const auto parts = children(statement);
      if (parts.size() == 1) expression(parts.front());
    } else if (kind == "return_statement") {
      const auto values = children(statement);
      if (values.size() == 1) {
        const auto candidate = binding(ref(values.front())).widget;
        if (candidate != no_widget) set_root(candidate);
        else if (native_constructor(call(values.front()))) set_root(widget(values.front()));
      }
      break;
    } else if (dynamic_ui(statement)) unresolved(statement);
  }
  scope_.pop_back();
}

bool Reader::emit(ImportedView& view, std::size_t index, NodeId parent, std::size_t depth,
          std::set<std::string>& slots) {
  if (view.design.nodes.size() >= maximum_nodes || depth > maximum_layout_depth) return false;
  const auto& wrapper = widgets_[index];
  if (generated_append_ && parent != 0 && wrapper.node.kind == Kind::column &&
      wrapper.node.spacing == 4 && wrapper.children.size() == 2) {
    const auto& label = widgets_[wrapper.children.front()];
    const auto& selection = widgets_[wrapper.children.back()];
    if (label.node.kind == Kind::label && label.node.label == selection.node.label &&
        (has_selection_options(selection.node.kind) || is_field_variant(selection.node.kind)) &&
        wrapper.node.flex == selection.node.flex)
      index = wrapper.children.back();
  }
  auto& item = widgets_[index];
  const auto id = view.design.next_id++;
  if (has_selection_options(item.node.kind) &&
      (!item.selection_initialized || !valid_selection(item.node.kind, item.node.selection)))
    opaque(item, item.node.label, Issue::invalid_properties);
  if (item.node.kind == Kind::paragraph && !valid_paragraph_text(item.node.value))
    opaque(item, "rich_text", Issue::invalid_properties);
  if (item.node.kind == Kind::table && !valid_table(item.node.table))
    opaque(item, "table", Issue::invalid_properties);
  if (!ts_node_is_null(item.rich_text_flex) && !item.opaque)
    flex(item, item.rich_text_flex);
  if (item.node.kind == Kind::slot && !slots.insert(item.node.value).second)
    opaque(item, "slot", Issue::invalid_properties);
  if (item.children.size() > child_limit(item.node.kind) ||
      (item.node.kind == Kind::form_field &&
       (item.children.size() != 1 || !accepts_child(item.node.kind, widgets_[item.children.front()].node.kind) ||
        widgets_[item.children.front()].opaque)))
    opaque(item, item.node.label, Issue::invalid_properties);
  if ((item.node.kind == Kind::tab_page && parent == 0) ||
      (item.node.kind == Kind::tabs && std::ranges::any_of(item.children, [&](std::size_t child) {
        return widgets_[child].children.size() > child_limit(Kind::tab_page);
      })))
    opaque(item, item.node.label, Issue::invalid_properties);
  item.node.id = id;
  item.node.parent = parent;
  const auto recovery = item.opaque ? Recovery::opaque : item.issues.empty() ? Recovery::complete : Recovery::partial;
  const auto excerpt = source_.substr(item.source.start, item.source.end - item.source.start);
  view.report.nodes.push_back({id, recovery, item.source, item.node.label, source_fingerprint(excerpt), item.issues});
  const auto position = view.design.nodes.size();
  view.design.nodes.push_back(item.node);
  if (!item.opaque) {
    for (std::size_t index = 0; index < item.children.size(); ++index) {
      if (item.initial_index == index) view.design.nodes[position].initial_page = view.design.next_id;
      if (item.children[index] == item.header_action) view.design.nodes[position].header_action = view.design.next_id;
      if (!emit(view, item.children[index], id, depth + 1, slots)) return false;
    }
  }
  return true;
}

}  // namespace cpp

bool cpp_import_available() { return true; }

namespace {

constexpr std::size_t maximum_cpp_functions = 256;

CppImportCandidates read_cpp_views(std::string_view source, std::string_view path,
                                  std::string_view function, std::size_t limit) {
  const auto tree = parse(source);
  if (!tree) return {{}, CppImportError::invalid_source};
  const auto root = ts_tree_root_node(tree.get());
  if (ts_node_has_error(root) || !bounded(root)) return {{}, CppImportError::invalid_source};
  std::vector<TSNode> definitions;
  functions(root, definitions);
  if (definitions.size() > maximum_cpp_functions) return {{}, CppImportError::invalid_source};
  const bool generated = source.starts_with("// Generated by Plainroot Designer.");
  const bool add_child = std::ranges::any_of(definitions, [&](TSNode definition) {
    return known_add_child(source, definition);
  });
  CppImportCandidates result;
  for (const auto definition : definitions) {
    auto name = function_name(source, definition);
    if (!function.empty() && function != name) continue;
    const auto body = field(definition, "body");
    const auto return_type = text(source, field(definition, "type"));
    if (return_type != "plainroot_ui_widget" && return_type != "auto" &&
        !has_call(body, source, "plainroot_ui_context_set_root_v1")) continue;
    const bool append = generated && known_generated_append(source, body);
    auto view = Reader(source, append, add_child).read(body, path);
    if (!view) continue;
    result.views.push_back({std::move(name), ts_node_start_byte(definition), std::move(*view)});
    if (result.views.size() == limit) break;
  }
  if (result.views.empty()) result.error = CppImportError::no_view;
  return result;
}

}  // namespace

CppImportCandidates find_cpp_views(std::string_view source, std::string_view path) {
  return read_cpp_views(source, path, {}, maximum_cpp_functions);
}

CppImportResult import_cpp_view(std::string_view source, std::string_view path, std::string_view function) {
  auto candidates = read_cpp_views(source, path, function, 2);
  if (candidates.views.empty()) return {{}, candidates.error};
  if (candidates.views.size() > 1) return {{}, CppImportError::ambiguous_view};
  return {std::move(candidates.views.front().view), CppImportError::none};
}

}  // namespace plainroot::designer

#else

namespace plainroot::designer {

bool cpp_import_available() { return false; }

CppImportCandidates find_cpp_views(std::string_view, std::string_view) {
  return {{}, CppImportError::unavailable};
}

CppImportResult import_cpp_view(std::string_view, std::string_view, std::string_view) {
  return {{}, CppImportError::unavailable};
}

}  // namespace plainroot::designer

#endif

namespace plainroot::designer {

bool is_cpp_view_path(std::string_view path) {
  return path.ends_with(".cpp") || path.ends_with(".cc") || path.ends_with(".cxx") ||
      path.ends_with(".hpp") || path.ends_with(".h");
}

}  // namespace plainroot::designer
