#pragma once

#include <string_view>

namespace plainroot::designer {

inline constexpr std::string_view cpp_repeat_fields = R"cpp(
  struct RepeatDeleter {
    void operator()(plainroot_toolkit_model_repeat* repeat) const {
      plainroot_toolkit_model_repeat_release_v1(repeat);
    }
  };
  using RepeatOwner = std::unique_ptr<plainroot_toolkit_model_repeat, RepeatDeleter>;
  struct RepeatBinding {
    RepeatOwner repeat;
    std::string_view id;
  };
  // Keep this Host alive through teardown of the widgets returned by create.
  std::array<RepeatBinding, 32> repeats{};
  std::size_t repeat_count = 0;
  void (*row_action)(void*, std::string_view, const plainroot_toolkit_model_value_v1&) = nullptr;
)cpp";

inline constexpr std::string_view cpp_repeat_api = R"cpp(// Publish on the UI thread after input dispatch returns.
inline plainroot_toolkit_result_v1 set_repeat_collection(const Host& host, std::string_view id,
    const plainroot_toolkit_model_collection_v1& snapshot, char* error = nullptr, std::size_t error_size = 0) {
  for (std::size_t index = 0; index < host.repeat_count; ++index) {
    const auto& binding = host.repeats[index];
    if (binding.id == id)
      return plainroot_toolkit_model_repeat_set_collection_v1(binding.repeat.get(), &snapshot, error, error_size);
  }
  return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
}

struct RepeatEventData {
  Host& host;
  plainroot_toolkit_model_value_v1 key;
  std::string key_text;

  RepeatEventData(Host& owner, const plainroot_toolkit_model_value_v1& item_key)
      : host(owner), key(item_key) {
    if (key.value_type == PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT) {
      key_text.assign(key.value.text.data, key.value.text.size);
      key.value.text.data = key_text.data();
    }
  }
};

inline void dispatch_repeat_action(void* data, std::string_view action) {
  auto& event = *static_cast<RepeatEventData*>(data);
  if (event.host.row_action) event.host.row_action(event.host.data, action, event.key);
}

inline const plainroot_toolkit_model_value_v1* repeat_field(
    const plainroot_toolkit_model_collection_v1* schema, const plainroot_toolkit_model_item_v1* item,
    std::string_view name) {
  for (std::uint32_t index = 0; index < schema->field_count; ++index) {
    const auto& field = schema->fields[index];
    if (std::string_view(field.name_utf8, field.name_length) == name) return &item->fields[index];
  }
  return nullptr;
}

)cpp";

inline constexpr std::string_view cpp_repeat_builder_start = R"cpp(
      [](void* data, [[maybe_unused]] plainroot_ui_context* context, plainroot_ui_widget* row,
          [[maybe_unused]] const plainroot_toolkit_model_collection_v1* schema,
          const plainroot_toolkit_model_item_v1* item, void** lease) -> plainroot_toolkit_result_v1 {
        try {
          auto& host = *static_cast<Host*>(data);
          auto event = std::make_unique<RepeatEventData>(host, item->key);
          auto* row_event = event.release();
          *lease = row_event;
          [[maybe_unused]] const auto translate = [&host](std::string_view text, std::string_view key) {
            return host.translate ? host.translate(host.data, text, key) : text;
          };
          [[maybe_unused]] const auto copy_translate = [&translate](std::string_view text, std::string_view key) {
            return std::string(translate(text, key));
          };
          [[maybe_unused]] const auto append = [row](plainroot_ui_widget* child, plainroot_ui_widget* parent = nullptr) {
            if (child && plainroot_ui_widget_add_child_v1(parent ? parent : row, child) == PLAINROOT_UI_RESULT_OK)
              return true;
            if (child) (void)plainroot_ui_widget_destroy_subtree_v1(child);
            return false;
          };
          const auto build = [&]() -> plainroot_ui_widget* {
)cpp";

inline constexpr std::string_view cpp_repeat_builder_end = R"cpp(            return row;
          };
          return build() ? PLAINROOT_TOOLKIT_RESULT_OK : PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
        } catch (const std::bad_alloc&) {
          return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
        } catch (...) {
          return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
        }
      },
      [](void* lease) { delete static_cast<RepeatEventData*>(lease); },
      &host};
)cpp";

}  // namespace plainroot::designer
