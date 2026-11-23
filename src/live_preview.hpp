#pragma once

#include "design_document.hpp"

#include <plainroot/ui/widgets.h>

namespace plainroot::designer {

struct DesignWidget {
  NodeId id;
  plainroot_ui_widget* widget;
};

class LivePreview {
 public:
  bool initialize(plainroot_ui_context* context, plainroot_ui_widget* parent,
                  plainroot_ui_widget_input_fn input, void* owner);
  bool update(const Document& design);
  const std::vector<DesignWidget>& items() const { return items_; }

 private:
  bool append_node(plainroot_ui_widget* root, const Node& node);

  plainroot_ui_context* context_ = nullptr;
  plainroot_ui_widget* host_ = nullptr;
  plainroot_ui_widget* content_ = nullptr;
  plainroot_ui_widget_input_fn input_ = nullptr;
  void* owner_ = nullptr;
  std::vector<DesignWidget> items_;
};

}  // namespace plainroot::designer
