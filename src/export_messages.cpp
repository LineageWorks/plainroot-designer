#include "export_messages.hpp"

#include "designer_ui_helpers.hpp"

#include <glib.h>

#include <algorithm>
#include <memory>

namespace plainroot::designer {
namespace {

std::string printable_name(const std::string& name) {
  if (g_utf8_validate(name.data(), name.size(), nullptr) &&
      std::ranges::none_of(name, [](unsigned char byte) { return byte < 0x20 || byte == 0x7f; })) return name;
  const std::unique_ptr<gchar, decltype(&g_free)> escaped(g_strescape(name.c_str(), nullptr), g_free);
  return escaped.get();
}

void append(std::string& details, const char* format, const std::string& name) {
  const std::unique_ptr<gchar, decltype(&g_free)> line(
      g_strdup_printf(format, printable_name(name).c_str()), g_free);
  if (!details.empty()) details += '\n';
  details += line.get();
}

}  // namespace

const char* export_status(ExportState state) {
  switch (state) {
    case ExportState::written: return _("Application exported to the generated folder.");
    case ExportState::current: return _("Generated files are up to date.");
    case ExportState::differences: return _("Generated files differ.");
    case ExportState::untracked: return _("This folder has no matching export history.");
    case ExportState::invalid_history: return _("The export history is unreadable or invalid.");
    case ExportState::unavailable: return _("Could not access the export folder.");
    case ExportState::failed: return _("Could not write the generated files.");
    case ExportState::not_durable: return _("Export written. Disk durability could not be confirmed.");
    case ExportState::retained_previous: return _("Designer kept the previous export in a separate folder.");
  }
  return "";
}

std::string export_details(const ApplicationExportResult& result, std::size_t limit) {
  std::string details;
  std::size_t count = 0;
  for (const auto& [name, difference] : result.files) {
    if (count++ == limit) {
      details += '\n';
      details += _("Use the command-line export check to see the remaining differences.");
      break;
    }
    switch (difference) {
      case ExportDifference::missing: append(details, _("%s is missing."), name); break;
      case ExportDifference::changed: append(details, _("%s differs from the expected file."), name); break;
      case ExportDifference::extra: append(details, _("%s is an unexpected entry."), name); break;
    }
  }
  if (!result.previous_directory.empty())
    append(details, _("The previous export is in %s."), result.previous_directory);
  return details;
}

}  // namespace plainroot::designer
