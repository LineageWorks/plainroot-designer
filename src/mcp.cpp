#include "mcp.hpp"

#include <nlohmann/json.hpp>

#include <limits>
#include <set>

namespace plainroot::designer {
namespace {

using Json = nlohmann::json;
constexpr unsigned maximum_page = 8;

std::optional<Json> parse(std::string_view input) {
  if (input.empty() || input.size() > maximum_mcp_message) return std::nullopt;
  try {
    std::vector<std::set<std::string>> keys;
    return Json::parse(input, [&](int depth, Json::parse_event_t event, Json& value) {
      if (depth > 12) throw std::invalid_argument("JSON nesting limit");
      if (event == Json::parse_event_t::object_start) keys.emplace_back();
      else if (event == Json::parse_event_t::object_end) keys.pop_back();
      else if (event == Json::parse_event_t::key && !keys.back().insert(value.get<std::string>()).second)
        throw std::invalid_argument("duplicate key");
      return true;
    });
  } catch (const Json::exception&) {
    return std::nullopt;
  } catch (const std::invalid_argument&) {
    return std::nullopt;
  }
}

std::optional<std::uint64_t> uint_value(const Json& value) {
  if (value.is_number_unsigned()) return value.get<std::uint64_t>();
  if (value.is_number_integer() && value.get<std::int64_t>() >= 0) return value.get<std::uint64_t>();
  return std::nullopt;
}

std::optional<NodeId> node_id(const Json& object, const char* key) {
  const auto found = object.find(key);
  if (found == object.end()) return std::nullopt;
  const auto value = uint_value(*found);
  return value && *value <= std::numeric_limits<NodeId>::max()
      ? std::optional(static_cast<NodeId>(*value)) : std::nullopt;
}

Json failure(std::string_view message) {
  return {{"isError", true}, {"content", Json::array({{{"type", "text"}, {"text", message}}})}};
}

Json success(Json data) {
  const auto text = data.dump();
  return {{"structuredContent", std::move(data)},
      {"content", Json::array({{{"type", "text"}, {"text", text}}})}};
}

std::string status_name(ProposalStatus status) {
  switch (status) {
    case ProposalStatus::pending: return "pending";
    case ProposalStatus::accepted: return "accepted";
    case ProposalStatus::rejected: return "rejected";
    case ProposalStatus::stale: return "stale";
    case ProposalStatus::invalid: return "invalid";
  }
  return {};
}

Json read(const Proposals& proposals, const Json& args) {
  if (!proposals.document()) return failure("Open a document in Designer.");
  const auto offset = uint_value(args.value("offset", Json(0)));
  const auto limit = uint_value(args.value("limit", Json(maximum_page)));
  const auto& nodes = proposals.document()->nodes;
  if (!offset || !limit || *offset > nodes.size() || !*limit || *limit > maximum_page ||
      args.size() != args.contains("offset") + static_cast<std::size_t>(args.contains("limit")))
    return failure("Invalid page arguments.");
  auto entries = Json::array();
  const auto end = std::min<std::size_t>(*offset + *limit, nodes.size());
  for (std::size_t index = *offset; index < end; ++index) {
    const auto& node = nodes[index];
    const auto next = std::find_if(nodes.begin() + index + 1, nodes.end(), [&](const Node& sibling) {
      return sibling.parent == node.parent;
    });
    entries.push_back({{"id", node.id}, {"kind", kind_name(node.kind)}, {"label", node.label},
        {"parentId", node.parent}, {"beforeId", next == nodes.end() ? 0 : next->id}});
  }
  Json data{{"documentId", proposals.document_id()}, {"baseRevision", proposals.revision()},
            {"nodes", std::move(entries)}};
  if (end != nodes.size()) data["nextOffset"] = end;
  return success(std::move(data));
}

std::optional<ProposalRequest> request(const Json& args) {
  if (args.size() != 4 || !args.contains("requestId") || !args["requestId"].is_string() ||
      !args.contains("documentId") || !args.contains("baseRevision") || !args.contains("edits")) return std::nullopt;
  const auto id = uint_value(args["documentId"]);
  const auto revision = uint_value(args["baseRevision"]);
  const auto& edits = args["edits"];
  if (!id || !revision || !edits.is_array() || edits.empty() || edits.size() > maximum_proposal_edits)
    return std::nullopt;
  ProposalRequest proposal{args["requestId"].get<std::string>(), *id, *revision, {}};
  for (const auto& edit : edits) {
    if (!edit.is_object() || !edit.contains("kind") || !edit["kind"].is_string()) return std::nullopt;
    const auto target = node_id(edit, "nodeId");
    if (!target || !*target) return std::nullopt;
    if (edit["kind"] == "rename" && edit.size() == 3 && edit.contains("label") && edit["label"].is_string())
      proposal.edits.emplace_back(RenameWidget{*target, edit["label"].get<std::string>()});
    else if (edit["kind"] == "move" && edit.size() == 4) {
      const auto parent = node_id(edit, "parentId");
      const auto before = node_id(edit, "beforeId");
      if (!parent || !before) return std::nullopt;
      proposal.edits.emplace_back(MoveWidget{*target, *parent, *before});
    } else return std::nullopt;
  }
  return proposal;
}

Json outcome(const Proposal& proposal, bool duplicate = false) {
  return success({{"requestId", proposal.request.request_id}, {"status", status_name(proposal.status)},
                  {"duplicate", duplicate}});
}

constexpr std::string_view tools_json = R"json({"tools":[
  {"name":"designer_read","description":"Read a page of widget IDs, labels and positions in the open Designer view.",
   "annotations":{"readOnlyHint":true},
   "inputSchema":{"type":"object","properties":{"offset":{"type":"integer","minimum":0},"limit":{"type":"integer","minimum":1,"maximum":8}},"additionalProperties":false}},
  {"name":"designer_propose","description":"Submit a typed widget edit group for review in the Designer window.",
   "inputSchema":{"type":"object","properties":{
     "requestId":{"type":"string","pattern":"^[A-Za-z0-9_-]{1,64}$"},
     "documentId":{"type":"integer","minimum":1},"baseRevision":{"type":"integer","minimum":1},
     "edits":{"type":"array","minItems":1,"maxItems":16,"items":{"oneOf":[
       {"type":"object","properties":{"kind":{"const":"rename"},"nodeId":{"type":"integer","minimum":1},"label":{"type":"string","minLength":1,"maxLength":160}},
        "required":["kind","nodeId","label"],"additionalProperties":false},
       {"type":"object","properties":{"kind":{"const":"move"},"nodeId":{"type":"integer","minimum":1},
         "parentId":{"type":"integer","minimum":0},"beforeId":{"type":"integer","minimum":0}},
        "required":["kind","nodeId","parentId","beforeId"],"additionalProperties":false}
     ]}}},"required":["requestId","documentId","baseRevision","edits"],"additionalProperties":false}},
  {"name":"designer_proposal_status","description":"Read the recorded status of a proposal in the active Designer session.",
   "annotations":{"readOnlyHint":true},"inputSchema":{"type":"object","properties":{"requestId":{"type":"string"}},
   "required":["requestId"],"additionalProperties":false}}
]})json";

bool known_tool(const Json& name) {
  return name == "designer_read" || name == "designer_propose" || name == "designer_proposal_status";
}

std::string error(const Json& id, int code, std::string_view message) {
  return Json({{"jsonrpc", "2.0"}, {"id", id}, {"error", {{"code", code}, {"message", message}}}}).dump();
}

std::string reply(const Json& id, Json result) {
  return Json({{"jsonrpc", "2.0"}, {"id", id}, {"result", std::move(result)}}).dump();
}

}  // namespace

std::string designer_tool(std::string_view input, Proposals& proposals, const Proposals::Validate& validate) {
  const auto message = parse(input);
  if (!message || !message->is_object()) return failure("Invalid tool request.").dump();
  const auto name = message->value("name", Json());
  const auto args = message->value("arguments", Json::object());
  if (!args.is_object()) return failure("Invalid tool arguments.").dump();
  if (name == "designer_read") return read(proposals, args).dump();
  if (name == "designer_proposal_status" && args.size() == 1 && args.contains("requestId") &&
      args["requestId"].is_string()) {
    const auto* proposal = proposals.find(args["requestId"].get<std::string>());
    return (proposal ? outcome(*proposal) : failure("Unknown request ID.")).dump();
  }
  if (name == "designer_propose") {
    auto typed = request(args);
    if (!typed) return failure("Invalid proposal arguments.").dump();
    const auto result = proposals.submit(std::move(*typed), validate);
    if (result.proposal) return outcome(*result.proposal, result.delivery == ProposalDelivery::retry).dump();
    if (result.delivery == ProposalDelivery::conflict)
      return failure("Request ID was already used with different content.").dump();
    if (result.delivery == ProposalDelivery::full)
      return failure("The session proposal limit has been reached.").dump();
    return failure("Invalid proposal arguments.").dump();
  }
  return failure("Unknown tool or invalid arguments.").dump();
}

std::string McpSession::message(std::string_view input, const ToolEndpoint& endpoint) {
  const auto message = parse(input);
  if (!message) return error(nullptr, -32700, "Parse error");
  if (!message->is_object()) return error(nullptr, -32600, "Invalid request");
  const auto method = message->value("method", Json());
  const auto id = message->value("id", Json());
  const auto params = message->value("params", Json::object());
  if (message->value("jsonrpc", Json()) != "2.0" || !method.is_string() ||
      (message->contains("id") && !id.is_string() && !id.is_number_integer()))
    return error(nullptr, -32600, "Invalid request");
  if (id.is_null()) {
    if (method == "notifications/initialized" && state_ == State::initializing) state_ = State::ready;
    return {};
  }
  if (method == "ping") return reply(id, Json::object());
  if (method == "initialize" && state_ == State::initial) {
    if (!params.is_object() || !params.value("protocolVersion", Json()).is_string() ||
        !params.value("capabilities", Json()).is_object() || !params.value("clientInfo", Json()).is_object())
      return error(id, -32602, "Invalid initialization parameters");
    const bool previous = params["protocolVersion"] == "2025-06-18";
    state_ = State::initializing;
    return reply(id, {{"protocolVersion", previous ? "2025-06-18" : "2025-11-25"},
        {"capabilities", {{"tools", Json::object()}}},
        {"serverInfo", {{"name", "plainroot-designer"}, {"version", "0.1.0"}}}});
  }
  if (state_ != State::ready) return error(id, -32002, "Server is not initialized");
  if (method == "tools/list") return reply(id, Json::parse(tools_json));
  if (method == "tools/call") {
    if (!params.is_object() || !known_tool(params.value("name", Json())))
      return error(id, -32602, "Unknown Designer tool");
    const auto result = parse(endpoint(params.dump()));
    return reply(id, result ? *result : failure("Could not reach the active Designer window."));
  }
  return error(id, -32601, "Method not found");
}

}  // namespace plainroot::designer
