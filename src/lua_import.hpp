#pragma once

#include "source_import.hpp"

namespace plainroot::designer {

std::optional<ImportedView> import_lua_view(std::string_view source, std::string_view path);

}  // namespace plainroot::designer
