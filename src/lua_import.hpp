#pragma once

#include "application_design.hpp"

namespace plainroot::designer {

// The bundle contains a new design and a machine-readable source report.
std::optional<ApplicationBundle> import_lua_view(std::string_view source, std::string_view path);

}  // namespace plainroot::designer
