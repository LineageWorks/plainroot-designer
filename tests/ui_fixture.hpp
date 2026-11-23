#pragma once

#include "native_context.hpp"

#include <cstdint>
#include <memory>
#include <string_view>

namespace fixture {

using Context = std::unique_ptr<plainroot_ui_context, decltype(&plainroot_ui_context_destroy)>;

inline Context create_context() {
  return {plainroot::designer::create_context("en", PLAINROOT_UI_TEXT_LTR),
          plainroot_ui_context_destroy};
}

inline bool layout(plainroot_ui_context* context, float width, float height) {
  const plainroot_ui_rect_v1 bounds{sizeof(plainroot_ui_rect_v1), 0, 0, width, height};
  return plainroot_ui_context_layout_v1(context, &bounds) == PLAINROOT_UI_RESULT_OK;
}

inline const plainroot_ui_widget* named(const plainroot_ui_widget* root, std::string_view name,
                                       std::uint32_t role = 0) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(root, &info) == PLAINROOT_UI_RESULT_OK &&
      (!role || info.role == role) && info.name_utf8 &&
      std::string_view(info.name_utf8, info.name_length) == name)
    return root;
  std::size_t count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(root, &count) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  for (std::size_t index = 0; index < count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(root, index, &child) == PLAINROOT_UI_RESULT_OK)
      if (auto* found = named(child, name, role)) return found;
  }
  return nullptr;
}

inline bool activate(const plainroot_ui_widget* root, std::string_view name,
                     std::uint32_t action = PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT,
                     std::uint32_t role = 0) {
  const auto* widget = named(root, name, role);
  return widget && plainroot_ui_widget_accessibility_perform_action_v1(
      const_cast<plainroot_ui_widget*>(widget), action) == PLAINROOT_UI_RESULT_OK;
}

}  // namespace fixture
