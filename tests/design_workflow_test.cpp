#include "design_files.hpp"
#include "designer_ui.hpp"
#include "ui_fixture.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>

namespace {

using namespace plainroot::designer;

struct TemporaryDirectory {
  std::filesystem::path path;
  ~TemporaryDirectory() {
    if (path.empty()) return;
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }
};

}  // namespace

int main() {
  char directory[] = "/tmp/plainroot-designer-test-XXXXXX";
  if (!mkdtemp(directory)) return 1;
  TemporaryDirectory temporary{directory};
  const auto path = (temporary.path / "design.json").string();
  const auto empty = encode_document({});
  if (!empty || write_design_file(path, *empty) != PLAINROOT_CORE_FS_OK) return 1;

  auto context = fixture::create_context();
  if (!context) return 1;
  DesignerUi ui(context.get(), PLAINROOT_UI_TEXT_LTR);
  if (!ui.build()) return 1;
  ui.open(path);
  if (!fixture::layout(context.get(), 1366, 768))
    return 1;
  const plainroot_ui_widget* root = nullptr;
  if (plainroot_ui_context_get_accessibility_root_v1(context.get(), &root) != PLAINROOT_UI_RESULT_OK)
    return 1;

  const auto act = [root, &context](std::string_view name, std::uint32_t role = 0) {
    if (fixture::activate(root, name, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT, role) &&
        fixture::layout(context.get(), 1366, 768))
      return true;
    std::cerr << "Could not activate " << name << '\n';
    return false;
  };
  if (!act("Label")) return 1;
  const auto* caption = fixture::named(root, "Widget label", PLAINROOT_UI_WIDGET_TEXT_FIELD);
  if (!caption || plainroot_ui_widget_set_text_v1(const_cast<plainroot_ui_widget*>(caption),
      "Appearance", 10) != PLAINROOT_UI_RESULT_OK)
    return 1;
  if (!act("Apply properties") || !act("Undo") || !act("Redo") || !act("Text field") ||
      !act("Switch") || !act("Button") || !act("Markdown") || !act("Save"))
    return 1;

  const auto saved = read_design_file(path);
  const auto design = saved ? decode_document(*saved) : std::nullopt;
  if (!design || design->nodes.size() != 5 || design->nodes.front().label != "Appearance" ||
      design->nodes.back().kind != Kind::markdown) {
    std::cerr << "The authored form did not save its controls and properties\n";
    return 1;
  }
  ui.open(path);
  if (!fixture::layout(context.get(), 1366, 768)) return 1;
  const bool caption_reopened = fixture::named(root, "Appearance");
  const bool preview_applied = act("Apply", PLAINROOT_UI_WIDGET_BUTTON);
  const bool action_shown = fixture::named(root, "Preview action: form.apply");
  if (!caption_reopened || !preview_applied || !action_shown) {
    std::cerr << "The reopened design did not recreate its native preview and sample action\n";
    std::cerr << "caption=" << caption_reopened << " apply=" << preview_applied
              << " action=" << action_shown << '\n';
    return 1;
  }
  if (write_design_file(path, *empty) != PLAINROOT_CORE_FS_OK || !act("Save") ||
      read_design_file(path) != empty) {
    std::cerr << "Saving over an externally changed design was not rejected\n";
    return 1;
  }
}
