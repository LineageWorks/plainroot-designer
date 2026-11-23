#include "mcp.hpp"

#include <nlohmann/json.hpp>

#include <cstdlib>
#include <iostream>

namespace {

void require(bool condition, const char* description) {
  if (condition) return;
  std::cerr << description << '\n';
  std::exit(1);
}

}  // namespace

int main() {
  using namespace plainroot::designer;
  using Json = nlohmann::json;
  const Document original{{
      Node{.id = 1, .kind = Kind::label, .label = "Appearance", .value = {}, .action = {}},
      Node{.id = 2, .kind = Kind::toggle, .label = "Dark theme", .value = {}, .action = {}},
      Node{.id = 3, .kind = Kind::label, .label = "Preferences", .value = {}, .action = {}},
  }, 4, 8};
  History history;
  history.reset(original);
  Proposals proposals;
  proposals.select(history.document());
  const auto doc = proposals.document_id();
  const auto revision = proposals.revision();
  const ProposalRequest accepted{"sample-rename-move", doc, revision,
      {RenameWidget{1, "Display"}, MoveWidget{2, 0, 1}}};
  require(proposals.submit(accepted).proposal->status == ProposalStatus::pending, "stage a valid group");
  auto candidate = proposals.preview(accepted.request_id);
  require(candidate && candidate->nodes.front().id == 2 &&
      find_node(*candidate, 1)->label == "Display" && history.document() == original, "preview is isolated");

  const ProposalRequest invalid{"invalid", doc, revision, {RenameWidget{1, "Hidden"}, MoveWidget{99, 0, 1}}};
  require(proposals.submit(invalid).proposal->status == ProposalStatus::invalid &&
      !proposals.preview(invalid.request_id) && history.document() == original, "validate the whole batch");
  const ProposalRequest rejected{"rejected", doc, revision, {RenameWidget{1, "Cancel"}}};
  require(proposals.submit(rejected).proposal->status == ProposalStatus::pending &&
      proposals.reject(rejected.request_id) && proposals.submit(rejected).proposal->status == ProposalStatus::rejected &&
      history.document() == original, "rejection is final and leaves the original");
  const ProposalRequest stale{"stale", doc, revision, {RenameWidget{3, "Stale"}}};
  require(proposals.submit(stale).proposal->status == ProposalStatus::pending, "queue another change");
  const auto commit = [&](Document next) { return history.commit(std::move(next)); };
  require(!proposals.accept(accepted.request_id, [](Document) { return false; }) &&
      proposals.find(accepted.request_id)->status == ProposalStatus::pending &&
      history.document() == original, "a failed commit preserves the pending proposal");
  require(proposals.accept(accepted.request_id, commit) && history.document() == *candidate &&
      proposals.find(stale.request_id)->status == ProposalStatus::stale &&
      !proposals.accept(stale.request_id, commit), "accept one group against its starting revision");
  const auto duplicate = proposals.submit(accepted);
  require(duplicate.delivery == ProposalDelivery::retry && duplicate.proposal->status == ProposalStatus::accepted &&
      !proposals.accept(accepted.request_id, commit), "duplicates cannot apply twice");
  auto conflict = accepted;
  conflict.edits = {RenameWidget{1, "Conflicting delivery"}};
  require(proposals.submit(conflict).delivery == ProposalDelivery::conflict, "reject changed request content");
  require(history.undo() && history.document() == original && !history.can_undo(), "one undo restores the group");
  proposals.observe(history.document());
  require(proposals.revision() > revision, "undo advances the proposal revision");
  proposals.select(history.document());
  require(proposals.document_id() != doc && proposals.submit(accepted).proposal->status == ProposalStatus::accepted,
      "new identity does not erase duplicate outcomes");

  McpSession session;
  const auto endpoint = [&](std::string_view input) { return designer_tool(input, proposals); };
  const auto call = [&](std::string_view input) { return Json::parse(session.message(input, endpoint)); };
  require(call(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})")["error"]["code"] == -32002,
      "tools wait for initialization");
  require(call(R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"probe","version":"1"}}})")["result"]["protocolVersion"] == "2025-11-25",
      "initialize over MCP");
  require(session.message(R"({"jsonrpc":"2.0","method":"notifications/initialized"})", endpoint).empty(),
      "initialized notification has no response");
  require(call(R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})")["result"]["tools"].size() == 3,
      "publish reads, proposals and status");
  const auto snapshot = call(R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"designer_read","arguments":{"limit":1}}})");
  require(snapshot["result"]["structuredContent"]["nodes"][0]["label"] == "Appearance" &&
      snapshot["result"]["structuredContent"]["nextOffset"] == 1, "read a bounded current document page");
  require(call(R"({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"designer_accept"}})")["error"]["code"] == -32602,
      "acceptance is outside the protocol");
  require(call(R"({"jsonrpc":"2.0","id":4,"id":5,"method":"ping"})")["error"]["code"] == -32700,
      "reject duplicate JSON object keys");
}
