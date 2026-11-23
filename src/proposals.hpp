#pragma once

#include "design_document.hpp"

#include <functional>
#include <variant>

namespace plainroot::designer {

inline constexpr std::size_t maximum_proposals = 128;
inline constexpr std::size_t maximum_proposal_edits = 16;
inline constexpr std::size_t maximum_proposal_id_bytes = 64;

struct RenameWidget {
  NodeId id;
  std::string label;
  bool operator==(const RenameWidget&) const = default;
};

struct MoveWidget {
  NodeId id;
  NodeId parent;
  NodeId before;
  bool operator==(const MoveWidget&) const = default;
};

using WidgetEdit = std::variant<RenameWidget, MoveWidget>;

struct ProposalRequest {
  std::string request_id;
  std::uint64_t document;
  std::uint64_t revision;
  std::vector<WidgetEdit> edits;
  bool operator==(const ProposalRequest&) const = default;
};

enum class ProposalStatus { pending, accepted, rejected, stale, invalid };
enum class ProposalDelivery { recorded, retry, conflict, full, invalid };

struct Proposal {
  ProposalRequest request;
  ProposalStatus status;
};

struct ProposalSubmission {
  const Proposal* proposal;
  ProposalDelivery delivery;
};

// All methods run on the document owner's thread. A new view gets a new
// identity. Edits, including undo and redo, advance rather than reuse revisions.
class Proposals {
 public:
  using Validate = std::function<bool(const Document&)>;
  using Commit = std::function<bool(Document)>;

  void select(std::optional<Document> document);
  void observe(const Document& document, bool revision_changed = false);

  const std::optional<Document>& document() const { return document_; }
  std::uint64_t document_id() const { return document_id_; }
  std::uint64_t revision() const { return revision_; }
  const Proposal* find(std::string_view request_id) const;
  const Proposal* next_pending() const;

  ProposalSubmission submit(ProposalRequest request, const Validate& validate = {});
  std::optional<Document> preview(std::string_view request_id) const;
  bool reject(std::string_view request_id);
  bool accept(std::string_view request_id, const Commit& commit);

 private:
  bool current(const ProposalRequest& request) const;
  void stale_pending();
  Proposal* pending(std::string_view request_id);

  std::optional<Document> document_;
  std::uint64_t document_id_ = 0;
  std::uint64_t revision_ = 0;
  std::vector<Proposal> proposals_;
};

}  // namespace plainroot::designer
