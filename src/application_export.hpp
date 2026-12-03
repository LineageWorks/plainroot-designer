#pragma once

#include "application_design.hpp"

namespace plainroot::designer {

enum class ExportState { written, current, differences, untracked, invalid_history, unavailable, failed,
                         not_durable, retained_previous };
enum class ExportDifference { missing, changed, extra };

struct ApplicationExportResult {
  ExportState state;
  std::map<std::string, ExportDifference> files;
  std::string previous_directory;
};

ApplicationExportResult regenerate_application_export(std::string_view directory, const ApplicationBundle& bundle);
ApplicationExportResult check_application_export(std::string_view directory, const ApplicationBundle& bundle,
                                                bool ignore_messages = false);

}  // namespace plainroot::designer
