#include "proposals.hpp"

#include <algorithm>
#include <set>
#include <type_traits>

namespace plainroot::designer {
namespace {

bool valid_request_id(std::string_view id) {
  return !id.empty() && id.size() <= maximum_proposal_id_bytes &&
      std::ranges::all_of(id, [](char byte) {
        return (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') ||
            (byte >= '0' && byte <= '9') || byte == '-' || byte == '_';
      });
}

std::optional<Document> apply_edits(const Document& original, const std::vector<WidgetEdit>& edits) {
  auto candidate = original;
  std::set<std::pair<NodeId, std::size_t>> edited;
  for (const auto& edit : edits) {
    const auto applied = std::visit([&](const auto& operation) {
      if (!edited.emplace(operation.id, edit.index()).second) return false;
      if constexpr (std::is_same_v<std::decay_t<decltype(operation)>, MoveWidget>) {
        return move_node(candidate, operation.id, operation.parent, operation.before);
      } else {
        const auto* node = find_node(candidate, operation.id);
        return node && node->label != operation.label && rename_node(candidate, operation.id, operation.label);
      }
    }, edit);
    if (!applied) return std::nullopt;
  }
  if (candidate == original || !encode_document(candidate)) return std::nullopt;
  return candidate;
}

}  // namespace

void Proposals::select(std::optional<Document> document) {
  document_ = std::move(document);
  ++document_id_;
  revision_ = document_ ? 1 : 0;
  stale_pending();
}

void Proposals::observe(const Document& document, bool revision_changed) {
  if (!document_) {
    select(document);
  } else if (revision_changed || *document_ != document) {
    document_ = document;
    ++revision_;
    stale_pending();
  }
}

bool Proposals::current(const ProposalRequest& request) const {
  return document_ && request.document == document_id_ && request.revision == revision_;
}

void Proposals::stale_pending() {
  for (auto& proposal : proposals_)
    if (proposal.status == ProposalStatus::pending) proposal.status = ProposalStatus::stale;
}

const Proposal* Proposals::find(std::string_view request_id) const {
  const auto result = std::ranges::find_if(proposals_, [&](const Proposal& proposal) {
    return proposal.request.request_id == request_id;
  });
  return result == proposals_.end() ? nullptr : &*result;
}

const Proposal* Proposals::next_pending() const {
  const auto result = std::ranges::find(proposals_, ProposalStatus::pending, &Proposal::status);
  return result == proposals_.end() ? nullptr : &*result;
}

ProposalSubmission Proposals::submit(ProposalRequest request, const Validate& validate) {
  if (!valid_request_id(request.request_id) || !request.document || !request.revision ||
      request.edits.empty() || request.edits.size() > maximum_proposal_edits)
    return {nullptr, ProposalDelivery::invalid};
  if (std::ranges::any_of(request.edits, [](const WidgetEdit& edit) {
        const auto* rename = std::get_if<RenameWidget>(&edit);
        return rename && rename->label.size() > maximum_label_bytes;
      })) return {nullptr, ProposalDelivery::invalid};
  if (const auto* existing = find(request.request_id))
    return existing->request == request ? ProposalSubmission{existing, ProposalDelivery::retry}
                                        : ProposalSubmission{nullptr, ProposalDelivery::conflict};
  if (proposals_.size() >= maximum_proposals) return {nullptr, ProposalDelivery::full};
  auto outcome = ProposalStatus::stale;
  if (current(request)) {
    const auto candidate = apply_edits(*document_, request.edits);
    outcome = candidate && (!validate || validate(*candidate)) ? ProposalStatus::pending : ProposalStatus::invalid;
  }
  proposals_.push_back({std::move(request), outcome});
  return {&proposals_.back(), ProposalDelivery::recorded};
}

std::optional<Document> Proposals::preview(std::string_view request_id) const {
  const auto* result = find(request_id);
  if (!result || result->status != ProposalStatus::pending || !current(result->request)) return std::nullopt;
  return apply_edits(*document_, result->request.edits);
}

Proposal* Proposals::pending(std::string_view request_id) {
  const auto result = std::ranges::find_if(proposals_, [&](const Proposal& proposal) {
    return proposal.request.request_id == request_id && proposal.status == ProposalStatus::pending;
  });
  return result == proposals_.end() || !current(result->request) ? nullptr : &*result;
}

bool Proposals::reject(std::string_view request_id) {
  auto* result = pending(request_id);
  if (!result) return false;
  result->status = ProposalStatus::rejected;
  return true;
}

bool Proposals::accept(std::string_view request_id, const Commit& commit) {
  auto* result = pending(request_id);
  if (!result || !commit) return false;
  auto candidate = apply_edits(*document_, result->request.edits);
  if (!candidate || !commit(*candidate)) return false;
  result->status = ProposalStatus::accepted;
  observe(*candidate);
  return true;
}

}  // namespace plainroot::designer
