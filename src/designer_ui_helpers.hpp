#pragma once

#include "cpp_import.hpp"
#include <plainroot/i18n/i18n.h>
#include <plainroot/ui/style.h>
#include <plainroot/ui/widgets.h>

#include <array>
#include <cstdio>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace plainroot::designer {

#define _(message) plainroot_i18n_gettext_v1("plainroot-designer", message)

inline const char* cpp_import_error(CppImportError error) {
  switch (error) {
    case CppImportError::unavailable:
      return _("C++ import requires Tree-sitter and the C++ grammar.");
    case CppImportError::invalid_source:
      return _("The file could not be parsed as bounded C++ source.");
    case CppImportError::no_view:
      return _("No supported C++ view was found in the selected source.");
    case CppImportError::ambiguous_view:
      return _("Multiple C++ views were found. Select a function with --import-cpp.");
    case CppImportError::none: return "";
  }
  return "";
}

inline std::uint32_t text_length(std::string_view text) {
  return static_cast<std::uint32_t>(text.size());
}

inline std::string widget_size_pixels(double width, double height) {
  std::array<char, 80> text{};
  const int length = std::snprintf(text.data(), text.size(), _("%.0f × %.0f px"), width, height);
  if (length <= 0 || static_cast<std::size_t>(length) >= text.size()) return {};
  return {text.data(), static_cast<std::size_t>(length)};
}

using WidgetOwner = std::unique_ptr<plainroot_ui_widget,
                                    decltype(&plainroot_ui_widget_destroy_subtree_v1)>;

inline WidgetOwner own_widget(plainroot_ui_widget* widget) {
  return WidgetOwner(widget, plainroot_ui_widget_destroy_subtree_v1);
}

inline bool add_child(plainroot_ui_widget* parent, plainroot_ui_widget* child) {
  auto owned = own_widget(child);
  if (parent == nullptr || child == nullptr ||
      plainroot_ui_widget_add_child_v1(parent, child) != PLAINROOT_UI_RESULT_OK)
    return false;
  (void)owned.release();
  return true;
}

inline bool replace_child(plainroot_ui_widget* parent, plainroot_ui_widget*& current,
                          plainroot_ui_widget* next) {
  if (!add_child(parent, next)) return false;
  if (current) (void)plainroot_ui_widget_destroy_subtree_v1(current);
  current = next;
  return true;
}

inline plainroot_ui_widget* label(plainroot_ui_context* context, std::string_view text,
                                 std::uint32_t color = PLAINROOT_UI_COLOR_ON_SURFACE_V3) {
  return plainroot_ui_label_create_v1(context, text.data(), text_length(text), color, 0.0F);
}

inline plainroot_ui_widget* heading(plainroot_ui_context* context, std::string_view text,
                                     std::uint32_t typography = PLAINROOT_UI_LABEL_TITLE_SMALL) {
  auto widget = own_widget(label(context, text));
  if (plainroot_ui_label_set_typography_v1(widget.get(), typography) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return widget.release();
}

inline bool name_widget(plainroot_ui_widget* widget, std::string_view name) {
  return plainroot_ui_widget_set_accessible_name_v1(widget, name.data(), text_length(name)) ==
      PLAINROOT_UI_RESULT_OK;
}

inline void replace_text(plainroot_ui_widget* widget, std::string_view text) {
  (void)plainroot_ui_widget_set_text_v1(widget, text.empty() ? "" : text.data(), text_length(text));
}

inline std::string_view field_text(plainroot_ui_widget* widget) {
  const char* bytes = nullptr;
  std::uint32_t length = 0;
  if (plainroot_ui_text_field_get_text_v1(widget, &bytes, &length) != PLAINROOT_UI_RESULT_OK ||
      bytes == nullptr)
    return {};
  return {bytes, length};
}

}  // namespace plainroot::designer
