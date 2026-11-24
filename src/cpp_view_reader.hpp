#pragma once

#include "cpp_view_syntax.hpp"

#include <limits>
#include <map>
#include <set>

namespace plainroot::designer::cpp {

inline constexpr std::size_t no_widget = std::numeric_limits<std::size_t>::max();

struct Widget {
  Node node;
  SourceRange source;
  bool opaque = false;
  std::vector<ImportIssue> issues;
  std::vector<std::size_t> children;
  std::size_t parent = no_widget;
  std::optional<unsigned> initial_index{};
  std::size_t header_action = no_widget;
  bool selection_initialized = false;
  TSNode rich_text_flex{};
};

struct Text {
  std::string value;
  bool translated = false;
};

struct CarouselLabels {
  Text previous;
  Text next;
  Text title;
};

struct Binding {
  std::size_t widget = no_widget;
  std::optional<Text> text;
  std::optional<CarouselLabels> carousel{};
  TSNode picker_options{};
  TSNode wall_time{};
  TSNode table_records{};
};

class Reader {
 public:
  Reader(std::string_view source, bool append, bool add_child)
      : source_(source), generated_append_(append), add_child_wrapper_(add_child) {}

  std::optional<ImportedView> read(TSNode body, std::string_view path);

 private:
  using Issue = ImportIssueKind;

  std::string_view bytes(TSNode node) const { return text(source_, node); }
  std::string call(TSNode node) const { return callee(source_, node); }
  std::string ref(TSNode node) const { return reference(source_, node); }

  Binding binding(std::string_view name) const;
  std::optional<Text> literal(TSNode expression) const;
  std::optional<double> number(TSNode expression) const;
  bool integer(TSNode expression, unsigned& target, unsigned min = 0, unsigned max = 256) const;
  std::optional<std::int32_t> selection_value(TSNode expression) const;
  std::optional<Text> counted_text(TSNode pointer, TSNode size) const;
  std::optional<CarouselLabels> carousel_labels(TSNode initializer) const;
  std::optional<std::string> civil_date(TSNode initializer) const;
  std::optional<std::string> wall_time(TSNode initializer) const;
  bool picker_options(Widget& widget, Kind kind, TSNode initializer) const;
  bool paging_labels(Widget& widget, const CarouselLabels& labels) const;
  bool caption(Widget& widget, TSNode pointer, TSNode size) const;
  void flex(Widget& widget, TSNode argument, double expected = 0) const;
  std::string action(TSNode callback) const;
  std::optional<std::string> bundled_icon(TSNode expression) const;
  bool known_widget(Widget& widget, std::string_view name, const std::vector<TSNode>& args);
  void property(std::string_view name, std::size_t target, const std::vector<TSNode>& args, TSNode at);
  void mount_slot(std::size_t target, TSNode id, TSNode at);

  static void issue(Widget& widget, Issue kind, SourceRange location, std::string_view property = {});
  void opaque(Widget& widget, std::string_view name, Issue reason);
  std::size_t store(Widget value);
  std::size_t widget(TSNode expression);
  void attach(std::size_t parent, TSNode child_expression, TSNode at);
  void attach_selection_option(Widget& parent, TSNode child_expression, TSNode at);
  bool direct_call(TSNode expression);
  void declare(TSNode statement);
  void expression(TSNode value);
  bool dynamic_ui(TSNode node) const;
  void unresolved(TSNode at);
  bool checked_failure(TSNode consequence) const;
  void guard(TSNode condition);
  void conditional(TSNode statement);
  void set_root(std::size_t value);
  void compound(TSNode body);
  bool emit(ImportedView& view, std::size_t index, NodeId parent, std::size_t depth,
            std::set<std::string>& slots);

  std::string_view source_;
  bool generated_append_;
  bool add_child_wrapper_;
  std::vector<std::map<std::string, Binding, std::less<>>> scope_;
  std::vector<Widget> widgets_;
  std::vector<std::size_t> dynamic_;
  std::vector<ImportIssue> view_issues_;
  std::size_t root_ = no_widget;
  bool invalid_ = false;
};

}  // namespace plainroot::designer::cpp
