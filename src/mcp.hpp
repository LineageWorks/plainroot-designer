#pragma once

#include "proposals.hpp"

namespace plainroot::designer {

inline constexpr std::size_t maximum_mcp_message = 64 * 1024;
using ToolEndpoint = std::function<std::string(std::string_view)>;

class McpSession {
 public:
  std::string message(std::string_view input, const ToolEndpoint& endpoint);

 private:
  enum class State { initial, initializing, ready };
  State state_ = State::initial;
};

std::string designer_tool(std::string_view input, Proposals& proposals,
                          const Proposals::Validate& validate = {});

}  // namespace plainroot::designer
