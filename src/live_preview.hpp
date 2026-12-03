#pragma once

#include "design_document.hpp"
#include "preview_image.hpp"

#include <plainroot/ui/widgets.h>

namespace plainroot::designer {

struct DesignWidget {
  NodeId id;
  plainroot_ui_widget* widget;
  NodeId parent = 0;
  Kind kind = Kind::label;
  NodeId header_action = 0;
  bool expanded = false;
  plainroot_ui_widget* menu_details = nullptr;
  TooltipProperties tooltip{};
};

class LivePreview {
 public:
  struct ResponsiveState {
    std::string_view label;
    unsigned breakpoint;
    bool wide;
    bool selection_hidden;
  };

  explicit LivePreview(const char* language) : language_(language ? language : "en") {}
  bool initialize(plainroot_ui_context* context, plainroot_ui_widget* parent,
                  plainroot_ui_widget_input_fn input, void* owner);
  bool update(const Document& design, NodeId selection);
  void set_viewport_size(unsigned width, unsigned height);
  void set_selection(NodeId id);
  void set_show_outlines(bool show);
  void set_blueprint(bool blueprint);
  const std::vector<DesignWidget>& items() const { return items_; }
  std::optional<ResponsiveState> responsive_state() const;
  bool set_image_sample(plainroot_toolkit_window* window, std::string key, const std::string& path);
  bool has_image_sample(std::string_view key) const;
  void clear_image_sample(std::string_view key);
  void clear_image_samples();

 private:
  struct ResponsiveBranch {
    NodeId id;
    plainroot_ui_widget* widget;
    NodeId narrow_child;
    unsigned breakpoint;
    std::string label;
  };
  struct ImageSample {
    std::string resource;
    PreviewImage image;
    bool used = false;
  };
  bool append_nodes(plainroot_ui_widget* parent, const Document& document, NodeId parent_id,
                    std::vector<DesignWidget>& items, std::vector<ResponsiveBranch>& branches);
  bool append_node(plainroot_ui_widget* root, const Node& node);
  bool append_chrome(plainroot_ui_widget* parent, const Document& document, const Node& node,
                     std::vector<DesignWidget>& items, bool carousel);
  bool append_menu_details(plainroot_ui_widget* parent, const Document& document, const Node& node,
                           std::vector<DesignWidget>& items, bool at_end);
  bool append_menu_entries(plainroot_ui_widget* parent, const Document& document, NodeId menu,
                           std::vector<DesignWidget>& items);
  bool register_chrome_widget(const Node& node, plainroot_ui_widget* widget, std::vector<DesignWidget>& items);
  void resolve_emphasis(const Document& design);
  void style_frame(const DesignWidget& item) const;
  void reveal_selection() const;

  plainroot_ui_context* context_ = nullptr;
  plainroot_ui_widget* host_ = nullptr;
  plainroot_ui_widget* content_ = nullptr;
  plainroot_ui_widget_input_fn input_ = nullptr;
  void* owner_ = nullptr;
  bool show_outlines_ = false;
  bool blueprint_ = false;
  std::vector<DesignWidget> items_;
  std::vector<ResponsiveBranch> branches_;
  unsigned viewport_width_ = 390;
  unsigned viewport_height_ = 844;
  NodeId selected_ = 0;
  std::string language_;
  std::array<bool, 3> attempted_emphasis_{};
  std::array<ImageSample, maximum_nodes> image_samples_{};
};

}  // namespace plainroot::designer
