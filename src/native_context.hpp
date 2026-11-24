#pragma once

#include <plainroot/toolkit/toolkit.h>

#include <cstdint>

namespace plainroot::designer {

inline plainroot_ui_context* create_context(const char* language, std::uint32_t direction,
                                            bool rich_text_emphasis = false) {
  plainroot_toolkit_font_resolver_options_v1 font_options{};
  font_options.struct_size = sizeof(font_options);
  font_options.language = language;
  auto* fonts = rich_text_emphasis
      ? plainroot_toolkit_font_set_create_with_emphasis_v1(&font_options)
      : plainroot_toolkit_font_set_create_v1(&font_options);
  if (!fonts) return nullptr;

  plainroot_ui_context_options_v5 options{};
  options.struct_size = sizeof(options);
  options.base.struct_size = sizeof(options.base);
  options.base.base.struct_size = sizeof(options.base.base);
  options.base.base.base.struct_size = sizeof(options.base.base.base);
  auto& base = options.base.base.base.base;
  base.struct_size = sizeof(base);
  base.language = language;
  base.text_direction = direction;
  auto* context = plainroot_toolkit_ui_context_create_with_fonts_v1(fonts, &options);
  plainroot_toolkit_font_set_destroy(fonts);
  return context;
}

}  // namespace plainroot::designer
