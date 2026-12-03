#pragma once

#include "application_export.hpp"

#include <limits>

namespace plainroot::designer {

const char* export_status(ExportState state);
std::string export_details(const ApplicationExportResult& result,
                           std::size_t limit = std::numeric_limits<std::size_t>::max());

}  // namespace plainroot::designer
