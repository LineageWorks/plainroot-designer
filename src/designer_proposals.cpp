#include "designer_ui.hpp"

#include "designer_ui_helpers.hpp"
#include "mcp.hpp"

#include <plainroot/ui/content.h>

#include <algorithm>
#include <cstdio>
#include <utility>

namespace plainroot::designer {
namespace {

std::string position_text(const Document& document, NodeId id) {
  const auto* node = find_node(document, id);
  const auto* parent = find_node(document, node->parent);
  const char* container = parent ? parent->label.c_str() : _("Root layout");
  const auto siblings = children_of(document, node->parent);
  const auto after = std::ranges::find(siblings, node) + 1;
  std::array<char, 512> text{};
  if (after == siblings.end())
    std::snprintf(text.data(), text.size(), _("At the end of %s"), container);
  else
    std::snprintf(text.data(), text.size(), _("In %s, before %s"), container, (*after)->label.c_str());
  return text.data();
}

std::string proposal_diff(const Proposal& proposal, const Document& before, const Document& after) {
  std::string details;
  for (const auto& edit : proposal.request.edits) {
    std::array<char, 1536> text{};
    if (const auto* rename = std::get_if<RenameWidget>(&edit)) {
      const auto* old = find_node(before, rename->id);
      std::snprintf(text.data(), text.size(), _("Rename widget %d from “%s” to “%s”."),
                    rename->id, old->label.c_str(), rename->label.c_str());
    } else {
      const auto& move = std::get<MoveWidget>(edit);
      const auto* old = find_node(before, move.id);
      std::snprintf(text.data(), text.size(), _("Move “%s” (widget %d)\nBefore — %s\nAfter — %s"),
          old->label.c_str(), move.id, position_text(before, move.id).c_str(),
          position_text(after, move.id).c_str());
    }
    if (!details.empty()) details += "\n\n";
    details += text.data();
  }
  return details;
}

}  // namespace

void DesignerUi::enable_agent() { agent_enabled_ = true; }

void DesignerUi::sync_agent_document(bool opened) {
  if (!agent_enabled_) return;
  const bool changed = std::exchange(agent_changed_, false);
  if (!document_open_) {
    if (proposals_.document()) proposals_.select(std::nullopt);
    agent_view_.clear();
    return;
  }
  if (!opened && !proposals_.document()) return;
  const std::string active = project_ ? project_->design.views[project_->current_view].id : "";
  if (opened || agent_view_ != active) {
    agent_view_ = active;
    proposals_.select(history_.document());
  } else {
    proposals_.observe(history_.document(), changed);
  }
}

std::optional<Document> DesignerUi::render_proposal(const Document& document) const {
  if (!project_) return document;
  auto project = project_->design;
  auto& view = project.views[project_->current_view];
  view.document = document;
  if (!encode_application(project)) return std::nullopt;
  return expand_view(project, view);
}

std::string DesignerUi::agent_message(std::string_view message) {
  sync_agent_document();
  const auto* before = proposals_.next_pending();
  const auto previous = before ? before->request.request_id : std::string{};
  auto result = designer_tool(message, proposals_,
      [this](const Document& document) { return render_proposal(document).has_value(); });
  update_menu_state();
  if (previous.empty() && proposals_.next_pending())
    status(_("Proposed edits are ready for review in the File menu."));
  return result;
}

bool DesignerUi::build_proposal_review(plainroot_ui_widget* parent) {
  proposal_review_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8, 0);
  proposal_preview_title_ = heading(context_, _("Proposed layout preview"));
  proposal_diff_host_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  auto* reject = button(Command::reject_proposal, _("Reject edits"), PLAINROOT_UI_BUTTON_STYLE_OUTLINED);
  auto* accept = button(Command::accept_proposal, _("Accept edits"), PLAINROOT_UI_BUTTON_STYLE_FILLED);
  if (!add_child(parent, proposal_review_) ||
      !add_child(proposal_review_, proposal_preview_title_) ||
      !add_child(proposal_review_, proposal_diff_host_) ||
      !add_child(proposal_review_, reject) || !add_child(proposal_review_, accept)) return false;
  for (auto* control : {reject, accept})
    if (plainroot_ui_widget_set_input_callbacks_v1(control, overlay_input, nullptr, nullptr, this) !=
        PLAINROOT_UI_RESULT_OK) return false;
  return true;
}

void DesignerUi::review_proposal() {
  if (finish_property_edit_first()) return;
  sync_agent_document();
  const auto* proposal = proposals_.next_pending();
  if (!proposal || !switch_to_preview()) return;
  const auto candidate = proposals_.preview(proposal->request.request_id);
  const auto rendered = candidate ? render_proposal(*candidate) : std::nullopt;
  if (!rendered) {
    status(_("This proposal can no longer be previewed."));
    return;
  }
  const auto details = proposal_diff(*proposal, history_.document(), *candidate);
  auto text = own_widget(plainroot_ui_rich_text_create_v1(context_, 268, 0));
  const bool diff_ready = text && plainroot_ui_rich_text_append_v1(text.get(), details.data(), text_length(details),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0, nullptr, 0, nullptr, nullptr) == PLAINROOT_UI_RESULT_OK &&
      replace_child(proposal_diff_host_, proposal_diff_, text.release());
  if (!diff_ready)
    (void)replace_child(proposal_diff_host_, proposal_diff_,
        label(context_, _("This proposal can no longer be previewed.")));
  proposal_preview_ready_ = diff_ready && preview_.update(*rendered, selection_);
  review_request_ = proposal->request.request_id;
  show_sheet(Sheet::proposal);

  // Validate the composed preview at the current window bounds before handing
  // it to the render loop. An invalid fit leaves the baseline view available.
  const plainroot_ui_widget* root = nullptr;
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  if (proposal_preview_ready_ &&
      plainroot_ui_context_get_accessibility_root_v1(context_, &root) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_bounds_v1(root, &bounds) == PLAINROOT_UI_RESULT_OK &&
      bounds.width > 0 && bounds.height > 0 &&
      plainroot_ui_context_layout_v1(context_, &bounds) != PLAINROOT_UI_RESULT_OK) {
    proposal_preview_ready_ = false;
    const auto original = render_proposal(history_.document());
    if (original) (void)preview_.update(*original, selection_);
    status(_("The proposed layout does not fit the current preview."));
  }
  replace_text(proposal_preview_title_, proposal_preview_ready_ ? _("Proposed layout preview") : _("Current layout"));
  (void)plainroot_ui_widget_set_enabled_v1(buttons_[static_cast<std::size_t>(Command::accept_proposal)],
      proposal_preview_ready_);
  if (window_) (void)plainroot_toolkit_window_request_redraw(window_);
}

void DesignerUi::restore_proposal_preview() {
  review_request_.clear();
  proposal_preview_ready_ = false;
  const auto rendered = render_proposal(history_.document());
  if (!rendered || !preview_.update(*rendered, selection_)) status(_("Could not update the design view."));
}

void DesignerUi::decide_proposal(bool accept) {
  if (sheet_ != Sheet::proposal || review_request_.empty() || (accept && !proposal_preview_ready_)) return;
  sync_agent_document();
  const bool decided = accept
      ? proposals_.accept(review_request_, [this](Document document) {
          return commit_design(std::move(document));
        })
      : proposals_.reject(review_request_);
  dismiss_sheet(true);
  if (accept && decided) {
    agent_changed_ = false;  // The successful proposal has advanced the revision.
    if (!refresh()) {
      status(_("Could not update the design view."));
      return;
    }
  }
  update_menu_state();
  status(!decided ? _("The proposal is no longer current.")
      : accept ? _("Proposed edits accepted.") : _("Proposed edits rejected."));
}

}  // namespace plainroot::designer
