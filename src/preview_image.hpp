#pragma once

#include <plainroot/toolkit/toolkit.h>

#include <optional>
#include <string>

namespace plainroot::designer {

struct PreviewImage {
  plainroot_render_image_id id = 0;
  uint32_t width = 1;
  uint32_t height = 1;
};

std::optional<PreviewImage> upload_preview_image(plainroot_toolkit_window* window,
    const std::string& path, plainroot_render_image_id existing);

}  // namespace plainroot::designer
