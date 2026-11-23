#pragma once

#include "design_document.hpp"
#include "live_preview.hpp"
#include "view_export.hpp"

#include <plainroot/toolkit/toolkit.h>

#include <array>

namespace plainroot::designer {

class DesignerUi {
 public:
  DesignerUi(plainroot_ui_context* context, std::uint32_t text_direction);
  bool build();
  void set_window(plainroot_toolkit_window* window) { window_ = window; }
  void open(std::string path);
  static int close_requested(void* data, plainroot_toolkit_window* window);

 private:
  enum class Command {
    new_document, open, save, save_as, undo, redo, add_label, add_field, add_switch,
    add_button, add_markdown, move_up, move_down, remove, apply, export_source, close,
    count,
  };
  enum class Chooser { none, open, save, cpp, lua };

  struct Action {
    DesignerUi* self;
    Command command;
  };
  struct Property {
    plainroot_ui_widget* group = nullptr;
    plainroot_ui_widget* input = nullptr;
  };

  plainroot_ui_widget* button(Command command, std::string_view caption);
  bool add_property(Property& property, std::string_view caption, std::uint32_t maximum,
                    bool multiline = false);
  bool build_authoring(plainroot_ui_widget* parent);
  bool build_preview(plainroot_ui_widget* parent);
  bool refresh();
  bool refresh_source();
  void refresh_inspector();
  void status(std::string_view message);
  void run(Command command);
  void add(Kind kind, std::string label, std::string value = {}, std::string action = {});
  void apply();
  void edit_order(Command command);
  const Node* selected_node() const;

  bool dirty() const { return saved_nodes_ != history_.document().nodes; }
  void new_document();
  void confirm_discard(Command continuation);
  void choose(Chooser action);
  void save_to(std::string path, bool compare_saved);
  void export_to(std::string_view path, Chooser target);

  static void activated(void* data, plainroot_ui_widget* widget);
  static void selected(void* data, plainroot_ui_widget* widget);
  static void source_selected(void* data, plainroot_ui_widget* widget);
  static void discard(void* data, plainroot_toolkit_window* window);
  static void dialog_closed(void* data, plainroot_toolkit_window* window,
                            plainroot_toolkit_dialog_dismiss_reason_v1 reason);
  static void chooser_closed(void* data, plainroot_toolkit_window* window,
                             plainroot_toolkit_file_chooser_result_v1 result,
                             const plainroot_toolkit_file_selection_v1* selections,
                             std::uint32_t count, const char* message);

  plainroot_ui_context* context_;
  std::uint32_t text_direction_;
  plainroot_toolkit_window* window_ = nullptr;
  std::array<Action, static_cast<std::size_t>(Command::count)> actions_{};
  std::array<plainroot_ui_widget*, static_cast<std::size_t>(Command::count)> buttons_{};
  plainroot_ui_widget* status_ = nullptr;
  plainroot_ui_widget* outline_host_ = nullptr;
  plainroot_ui_widget* outline_ = nullptr;
  plainroot_ui_widget* properties_ = nullptr;
  Property caption_;
  Property sample_;
  Property markdown_;
  Property action_name_;
  plainroot_ui_widget* checked_ = nullptr;
  plainroot_ui_widget* code_host_ = nullptr;
  plainroot_ui_widget* code_ = nullptr;

  History history_;
  LivePreview preview_;
  ViewSources sources_;
  std::vector<Node> saved_nodes_;
  std::string saved_bytes_;
  std::string path_;
  NodeId selection_ = 0;
  bool updating_outline_ = false;
  bool show_lua_ = false;
  bool discard_confirmed_ = false;
  bool allow_close_ = false;
  Command after_discard_ = Command::count;
  Chooser chooser_ = Chooser::none;
};

}  // namespace plainroot::designer
