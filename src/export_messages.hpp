#pragma once

#include "application_export.hpp"
#include "design_document.hpp"

#include <limits>

namespace plainroot::designer {

const char* export_status(ExportState state);
std::string export_details(const ApplicationExportResult& result,
                           std::size_t limit = std::numeric_limits<std::size_t>::max());
std::string design_read_issue(const DesignReadIssue& issue);

}  // namespace plainroot::designer
