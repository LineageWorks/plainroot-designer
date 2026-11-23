#pragma once

#include "design_document.hpp"

#include <plainroot/ui/widgets.h>

namespace plainroot::designer {

class LivePreview {
 public:
  bool initialize(plainroot_ui_context* context, plainroot_ui_widget* parent);
  bool update(const Document& design);

 private:
  struct Action {
    plainroot_ui_widget* widget;
    std::string name;
  };

  static void activated(void* data, plainroot_ui_widget* widget);
  bool append_node(plainroot_ui_widget* root, const Node& node,
                   std::vector<Action>& actions);

  plainroot_ui_context* context_ = nullptr;
  plainroot_ui_widget* host_ = nullptr;
  plainroot_ui_widget* content_ = nullptr;
  plainroot_ui_widget* output_ = nullptr;
  std::vector<Action> actions_;
};

}  // namespace plainroot::designer
