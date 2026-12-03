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

std::string short_identifier(const std::string& name) {
  if (name.size() <= maximum_label_bytes) return printable_name(name);
  std::size_t end = maximum_label_bytes;
  while ((static_cast<unsigned char>(name[end]) & 0xc0) == 0x80) --end;
  return printable_name(name.substr(0, end)) + "…";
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

std::string design_read_issue(const DesignReadIssue& issue) {
  if (!issue.node) return {};
  const auto identifier = short_identifier(issue.unsupported_kind ? *issue.unsupported_kind : issue.field);
  const char* format = issue.unsupported_kind ? _("Widget %d uses the unsupported type “%s”.")
                                             : _("Widget %d has an invalid or unsupported “%s” field.");
  const std::unique_ptr<gchar, decltype(&g_free)> message(g_strdup_printf(format, issue.node,
      identifier.c_str()), g_free);
  std::string details = message.get();
  if (!issue.view.empty()) {
    const auto name = short_identifier(issue.view);
    const std::unique_ptr<gchar, decltype(&g_free)> view(g_strdup_printf(_("View “%s”."), name.c_str()), g_free);
    details += ' ';
    details += view.get();
  }
  return details;
}

}  // namespace plainroot::designer
