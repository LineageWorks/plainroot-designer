#pragma once

#include "design_document.hpp"

typedef struct plainroot_ui_widget plainroot_ui_widget;
typedef struct plainroot_ui_context plainroot_ui_context;

namespace plainroot::designer {

struct BuiltinWidget {
  std::string_view name;
  std::string_view description;
  std::string_view package;
  std::string_view slot_prefix;
};

const BuiltinWidget& builtin_widget(SlotPreview preview, Kind kind = Kind::slot);
bool append_builtin_preview(plainroot_ui_context* context, plainroot_ui_widget* parent, const Node& node);

}  // namespace plainroot::designer
