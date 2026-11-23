#pragma once

#include "design_document.hpp"

namespace plainroot::designer {

struct ViewSources {
  std::string cpp;
  std::string lua;
};

std::optional<ViewSources> generate_views(const Document& document);

}  // namespace plainroot::designer
