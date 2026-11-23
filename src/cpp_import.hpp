#pragma once

#include "source_import.hpp"

namespace plainroot::designer {

enum class CppImportError { none, unavailable, invalid_source, no_view, ambiguous_view };

struct CppImportResult {
  std::optional<ImportedView> view;
  CppImportError error = CppImportError::none;
};

CppImportResult import_cpp_view(std::string_view source, std::string_view path,
                               std::string_view function = {});
bool cpp_import_available();
bool is_cpp_view_path(std::string_view path);

}  // namespace plainroot::designer
