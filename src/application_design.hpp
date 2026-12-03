#pragma once

#include "design_document.hpp"

#include <map>
#include <variant>

namespace plainroot::designer {

inline constexpr unsigned maximum_application_id_bytes = 255;
inline constexpr std::size_t maximum_application_shortcuts = 48;
inline constexpr std::size_t maximum_shortcut_bytes = 64;

using Parameter = std::variant<std::string, bool, unsigned>;

struct ViewInstance {
  NodeId id = 0;
  std::string partial;
  NodeId parent = 0;
  NodeId before = 0;
  std::map<std::string, Parameter> overrides;
};

struct ViewParameter {
  std::string id;
  NodeId node = 0;
  std::string property;
};

enum class ViewRole { page, partial, dialog };

enum class DialogPresentation { host, side_sheet, bottom_sheet, confirmation };

struct ApplicationDialog {
  DialogPresentation presentation = DialogPresentation::host;
  std::string message;
  std::string confirm_label;
  std::string confirm_action;
  std::string cancel_label;
  std::string cancel_action;
};

struct ApplicationView {
  std::string id;
  std::string title;
  ViewRole role = ViewRole::page;
  Document document;
  std::vector<ViewInstance> instances;
  std::vector<ViewParameter> parameters;
  std::string destination_icon{};
  std::string tab_group{};
  ApplicationDialog dialog{};
};

struct ApplicationShortcut {
  std::string scope;
  std::string command;
  std::string chord;
};

struct ApplicationCredit {
  std::string role;
  std::string name;
};

struct ApplicationAbout {
  std::string title;
  std::string logo_resource;
  std::vector<ApplicationCredit> credits;
};

struct ApplicationDesign {
  std::string id;
  std::string name;
  std::string version;
  std::string summary;
  std::string initial_route;
  std::vector<ApplicationView> views;
  std::vector<ApplicationShortcut> shortcuts;
  ApplicationAbout about{};
};

using ApplicationBundle = std::map<std::string, std::string>;

std::optional<Parameter> parameter_default(const ApplicationView& view, const ViewParameter& parameter);
std::string view_action_id(const ApplicationView& view);
std::string_view dialog_presentation_name(DialogPresentation presentation);
bool valid_application_action_target(const ApplicationDesign& application, std::string_view action);
bool can_group_application_page(const ApplicationDesign& application, const ApplicationView& page,
                                const ApplicationView& destination);
bool rename_application_view(ApplicationDesign& application, std::string_view old_id, std::string_view new_id);
std::optional<ApplicationDesign> decode_application(std::string_view bytes, DesignReadIssue* issue = nullptr);
std::optional<std::string> encode_application(const ApplicationDesign& application);
std::optional<Document> expand_view(const ApplicationDesign& application, const ApplicationView& view);
std::optional<ApplicationBundle> generate_application(const ApplicationDesign& application);

}  // namespace plainroot::designer
