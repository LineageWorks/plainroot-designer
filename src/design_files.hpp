#pragma once

#include "application_design.hpp"

#include <plainroot/core/filesystem.h>

#include <optional>
#include <string>
#include <string_view>

namespace plainroot::designer {

std::optional<std::string> read_design_file(std::string_view path);
std::optional<std::string> read_project_view(const char* project, const char* relative_view);
plainroot_core_fs_result_v1 write_design_file(std::string_view path, std::string_view bytes);
bool same_file(std::string_view left, std::string_view right);
bool write_application_bundle(std::string_view path, const ApplicationBundle& files);

}  // namespace plainroot::designer
