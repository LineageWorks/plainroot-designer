#include "preview_image.hpp"

#include <plainroot/image/image.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <vector>

namespace plainroot::designer {

std::optional<PreviewImage> upload_preview_image(plainroot_toolkit_window* window,
    const std::string& path, plainroot_render_image_id existing) {
  try {
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) return std::nullopt;
    plainroot_image* decoded = nullptr;
    if (plainroot_image_load_file_v1(path.c_str(), &decoded, nullptr, 0) != PLAINROOT_IMAGE_RESULT_OK)
      return std::nullopt;
    std::unique_ptr<plainroot_image, decltype(&plainroot_image_destroy)> owner(decoded, plainroot_image_destroy);
    plainroot_image_data_v1 data{};
    data.struct_size = sizeof(data);
    if (plainroot_image_get_data_v1(owner.get(), &data) != PLAINROOT_IMAGE_RESULT_OK)
      return std::nullopt;

    plainroot_toolkit_image_data_v1 upload{sizeof(upload), data.width, data.height,
        data.row_stride, data.rgba, data.byte_count};
    constexpr uint32_t preview_maximum = 1536;
    const auto longest_edge = std::max(data.width, data.height);
    std::vector<uint8_t> pixels;
    if (longest_edge > preview_maximum) {
      upload.width = std::max(1U, data.width * preview_maximum / longest_edge);
      upload.height = std::max(1U, data.height * preview_maximum / longest_edge);
      upload.row_stride = upload.width * 4U;
      pixels.resize(upload.row_stride * upload.height);
      for (uint32_t y = 0; y < upload.height; ++y) {
        const auto source_y = y * data.height / upload.height;
        const auto* row = data.rgba + data.row_stride * source_y;
        auto* destination = pixels.data() + upload.row_stride * y;
        for (uint32_t x = 0; x < upload.width; ++x) {
          const auto source_x = x * data.width / upload.width;
          std::copy_n(row + source_x * 4U, 4, destination + x * 4U);
        }
      }
      upload.rgba = pixels.data();
      upload.byte_count = pixels.size();
    }
    auto id = existing;
    const auto result = id != 0
        ? plainroot_toolkit_window_update_image_v1(window, id, &upload, nullptr, 0)
        : plainroot_toolkit_window_create_image_v1(window, &upload, &id, nullptr, 0);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) return std::nullopt;
    return PreviewImage{id, data.width, data.height};
  } catch (...) {
    return std::nullopt;
  }
}

}  // namespace plainroot::designer
