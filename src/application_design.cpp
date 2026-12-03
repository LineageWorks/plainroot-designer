#include "application_design.hpp"
#include "component_appearance.hpp"

#include <plainroot/toolkit/toolkit.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <limits>
#include <set>
#include <tuple>

namespace plainroot::designer {
namespace {

using Json = nlohmann::ordered_json;
constexpr std::size_t maximum_views = 12;
constexpr auto maximum_id = std::numeric_limits<NodeId>::max() - 1;

std::string_view role_name(ViewRole role) {
  switch (role) {
    case ViewRole::page: return "page";
    case ViewRole::partial: return "partial";
    case ViewRole::dialog: return "dialog";
  }
  return {};
}

ViewRole read_role(const Json& value) {
  for (const auto role : {ViewRole::page, ViewRole::partial, ViewRole::dialog})
    if (value == role_name(role)) return role;
  throw std::invalid_argument("unknown view role");
}

ApplicationDialog read_dialog(const Json& record) {
  if (!record.is_object()) throw std::invalid_argument("invalid dialog presentation");
  const auto& presentation = record.at("presentation");
  for (const auto sheet : {DialogPresentation::side_sheet, DialogPresentation::bottom_sheet})
    if (record.size() == 1 && presentation == dialog_presentation_name(sheet)) {
      ApplicationDialog dialog{};
      dialog.presentation = sheet;
      return dialog;
    }
  if (record.size() == 6 && presentation == dialog_presentation_name(DialogPresentation::confirmation))
    return {DialogPresentation::confirmation, record.at("message").get<std::string>(),
        record.at("confirm_label").get<std::string>(), record.at("confirm_action").get<std::string>(),
        record.at("cancel_label").get<std::string>(), record.at("cancel_action").get<std::string>()};
  throw std::invalid_argument("invalid dialog presentation");
}

bool valid_dialog(const ApplicationDesign& application, const ApplicationView& view) {
  const auto& dialog = view.dialog;
  if (dialog.presentation != DialogPresentation::host && view.role != ViewRole::dialog) return false;
  if (dialog.presentation == DialogPresentation::confirmation) {
    return view.document.nodes.empty() && view.instances.empty() && valid_paragraph_text(dialog.message) &&
        valid_label(dialog.confirm_label) && valid_label(dialog.cancel_label) &&
        valid_action_id(dialog.confirm_action) && valid_application_action_target(application, dialog.confirm_action) &&
        (dialog.cancel_action.empty() || (valid_action_id(dialog.cancel_action) &&
            valid_application_action_target(application, dialog.cancel_action)));
  }
  return !dialog_presentation_name(dialog.presentation).empty() && dialog.message.empty() &&
      dialog.confirm_label.empty() && dialog.confirm_action.empty() && dialog.cancel_label.empty() &&
      dialog.cancel_action.empty();
}

NodeId id_field(const Json& value, bool zero_allowed = false) {
  if (!value.is_number_integer() || value < (zero_allowed ? 0 : 1) || value > maximum_id)
    throw std::invalid_argument("invalid node ID");
  return value.get<NodeId>();
}

bool valid_application_id(std::string_view id) {
  if (id.size() > maximum_application_id_bytes || id.find('.') == std::string_view::npos) return false;
  while (true) {
    const auto separator = id.find('.');
    const auto segment = id.substr(0, separator);
    if (segment.empty() || segment.front() == '-' || segment.back() == '-' ||
        !std::ranges::all_of(segment, [](char value) {
          return (value >= 'a' && value <= 'z') || (value >= '0' && value <= '9') || value == '-';
        })) return false;
    if (separator == std::string_view::npos) return true;
    id.remove_prefix(separator + 1);
  }
}

Parameter read_parameter(const Json& value) {
  if (value.is_string()) return value.get<std::string>();
  if (value.is_boolean()) return value.get<bool>();
  if (value.is_number_integer() && value >= 0 && value <= 4096) return value.get<unsigned>();
  throw std::invalid_argument("invalid parameter value");
}

bool set_parameter(Node& node, std::string_view property, const Parameter& value) {
  if (const auto* text = std::get_if<std::string>(&value)) {
    if (property == "label") node.label = *text;
    else if (property == "value") node.value = *text;
    else if (property == "placeholder" && node.kind == Kind::text_area) node.placeholder = *text;
    else return false;
  } else if (const auto* checked = std::get_if<bool>(&value)) {
    if (property != "checked" || !is_boolean(node.kind)) return false;
    node.checked = *checked;
  } else if (const auto* number = std::get_if<unsigned>(&value)) {
    const auto descriptor = std::ranges::find(integer_properties, property, &IntegerProperty::key);
    if (descriptor == integer_properties.end() || !integer_property_applies(*descriptor, node.kind)) return false;
    node.*descriptor->value = *number;
  } else {
    return false;
  }
  return true;
}

std::optional<Parameter> node_parameter(const Node& node, std::string_view property) {
  if (property == "label") return node.label;
  if (property == "value" && (node.kind == Kind::text_field || node.kind == Kind::validated_text ||
      node.kind == Kind::markdown || node.kind == Kind::paragraph || node.kind == Kind::text_area)) return node.value;
  if (property == "placeholder" && node.kind == Kind::text_area) return node.placeholder;
  if (property == "checked" && is_boolean(node.kind)) return node.checked;
  const auto descriptor = std::ranges::find(integer_properties, property, &IntegerProperty::key);
  if (descriptor != integer_properties.end() && integer_property_applies(*descriptor, node.kind))
    return node.*descriptor->value;
  return std::nullopt;
}

NodeId clone_id(NodeId instance, NodeId original) {
  std::uint32_t value = 2166136261U;
  for (auto part : {static_cast<std::uint32_t>(instance), static_cast<std::uint32_t>(original)})
    for (auto offset = 0U; offset < 32; offset += 8)
      value = (value ^ ((part >> offset) & 255U)) * 16777619U;
  return static_cast<NodeId>(value % static_cast<std::uint32_t>(maximum_id)) + 1;
}

bool expand_instances(const ApplicationDesign& application, const ApplicationView& view,
                      NodeId namespace_id, NodeId root, Document& output,
                      std::set<std::string_view>& active, std::set<NodeId>& ids) {
  if (active.size() >= maximum_layout_depth || !active.insert(view.id).second) return false;
  const auto translate = [namespace_id, root](NodeId id) {
    if (id == 0) return root;
    return namespace_id == 0 ? id : clone_id(namespace_id, id);
  };

  for (const auto& reference : view.instances) {
    const auto definition = std::ranges::find(application.views, reference.partial, &ApplicationView::id);
    if (definition == application.views.end() || definition->role != ViewRole::partial ||
        (reference.parent && !find_node(view.document, reference.parent)) ||
        (reference.before && (!find_node(view.document, reference.before) ||
            find_node(view.document, reference.before)->parent != reference.parent)))
      return false;

    auto partial = *definition;
    for (const auto& [key, value] : reference.overrides) {
      const auto parameter = std::ranges::find(partial.parameters, key, &ViewParameter::id);
      if (parameter == partial.parameters.end()) return false;
      const auto node = std::ranges::find(partial.document.nodes, parameter->node, &Node::id);
      if (node == partial.document.nodes.end() || !set_parameter(*node, parameter->property, value))
        return false;
    }
    if (!valid_document(partial.document) ||
        output.nodes.size() + partial.document.nodes.size() + 1 > maximum_nodes)
      return false;

    const auto wrapper_id = translate(reference.id);
    if (!ids.insert(wrapper_id).second) return false;
    Node wrapper{wrapper_id, Kind::column, partial.title, {}, {}, false, translate(reference.parent)};
    wrapper.spacing = partial.document.root_spacing;
    const auto before = reference.before
        ? std::ranges::find(output.nodes, translate(reference.before), &Node::id)
        : output.nodes.end();
    output.nodes.insert(before, std::move(wrapper));
    for (const auto& source : partial.document.nodes) {
      auto clone = source;
      clone.id = clone_id(wrapper_id, source.id);
      if (!ids.insert(clone.id).second) return false;
      clone.parent = source.parent == 0 ? wrapper_id : clone_id(wrapper_id, source.parent);
      if (source.initial_page) clone.initial_page = clone_id(wrapper_id, source.initial_page);
      if (source.header_action) clone.header_action = clone_id(wrapper_id, source.header_action);
      output.nodes.push_back(std::move(clone));
    }
    if (!expand_instances(application, partial, wrapper_id, wrapper_id, output, active, ids))
      return false;
  }

  active.erase(view.id);
  return true;
}

bool valid_application(const ApplicationDesign& application) {
  if (!valid_application_id(application.id) || !valid_label(application.name) ||
      !valid_label(application.version) || (!application.summary.empty() && !valid_label(application.summary)) ||
      application.views.empty() || application.views.size() > maximum_views ||
      application.shortcuts.size() > maximum_application_shortcuts)
    return false;

  const auto& about = application.about;
  if ((!about.title.empty() && !valid_label(about.title)) || !valid_numeric_key(about.logo_resource) ||
      about.credits.size() > PLAINROOT_TOOLKIT_ABOUT_MAX_CREDITS) return false;
  for (const auto& credit : about.credits) {
    if (credit.role.size() > PLAINROOT_TOOLKIT_ABOUT_MAX_CREDIT_ROLE_BYTES ||
        !valid_label(credit.role) || !valid_label(credit.name)) return false;
  }

  std::set<std::string_view> view_ids;
  std::set<NodeId> project_ids;
  for (const auto& view : application.views) {
    if (!valid_project_id(view.id) || !valid_label(view.title) || role_name(view.role).empty() ||
        !view_ids.insert(view.id).second || !valid_document(view.document) ||
        view.instances.size() > maximum_nodes || view.parameters.size() > maximum_nodes ||
        (!view.parameters.empty() && view.role != ViewRole::partial) || !valid_dialog(application, view))
      return false;
    if ((!view.destination_icon.empty() || !view.tab_group.empty()) && view.role != ViewRole::page) return false;
    if (!view.destination_icon.empty() && !bundled_icon_id(view.destination_icon)) return false;
    if (!view.tab_group.empty()) {
      const auto destination = std::ranges::find(application.views, view.tab_group, &ApplicationView::id);
      if (destination == application.views.end() || !can_group_application_page(application, view, *destination))
        return false;
    }
    for (const auto& node : view.document.nodes)
      if (!project_ids.insert(node.id).second) return false;
    for (const auto& instance : view.instances)
      if (instance.id <= 0 || instance.id > maximum_id || !project_ids.insert(instance.id).second) return false;
    std::set<std::string_view> parameter_ids;
    std::set<std::pair<NodeId, std::string_view>> parameter_targets;
    for (const auto& parameter : view.parameters) {
      if (!valid_project_id(parameter.id) || !parameter_ids.insert(parameter.id).second ||
          !parameter_targets.emplace(parameter.node, parameter.property).second ||
          !parameter_default(view, parameter)) return false;
    }
  }
  const auto initial = std::ranges::find(application.views, application.initial_route, &ApplicationView::id);
  if (initial == application.views.end() || initial->role != ViewRole::page) return false;

  std::set<std::tuple<std::string_view, std::uint32_t, std::uint32_t>> chords;
  std::set<std::pair<std::string_view, std::string_view>> commands;
  for (const auto& shortcut : application.shortcuts) {
    std::uint32_t key = 0;
    std::uint32_t modifiers = 0;
    if ((shortcut.scope != "application" && shortcut.scope != "window" && shortcut.scope != "modal") ||
        !valid_action_id(shortcut.command) || shortcut.chord.size() > maximum_shortcut_bytes ||
        plainroot_toolkit_shortcut_parse_v1(shortcut.chord.c_str(), &key, &modifiers) !=
            PLAINROOT_TOOLKIT_RESULT_OK || !chords.emplace(shortcut.scope, key, modifiers).second ||
        !commands.emplace(shortcut.scope, shortcut.command).second) return false;
  }
  for (const auto& view : application.views) {
    const auto expanded = expand_view(application, view);
    if (!expanded) return false;
    for (const auto& node : expanded->nodes) {
      if (node.kind == Kind::navigation_drawer) {
        for (const auto& option : node.selection.options) {
          const auto target = std::ranges::find(application.views, option.route, &ApplicationView::id);
          if (target == application.views.end() || target->role != ViewRole::page) return false;
        }
      }
      if (!valid_application_action_target(application, node.action) ||
          !valid_application_action_target(application, node.secondary_action)) return false;
      for (const auto& span : node.spans)
        if (!valid_application_action_target(application, span.action)) return false;
    }
  }
  return true;
}

}  // namespace

std::optional<Parameter> parameter_default(const ApplicationView& view, const ViewParameter& parameter) {
  const auto* node = find_node(view.document, parameter.node);
  return node ? node_parameter(*node, parameter.property) : std::nullopt;
}

std::string view_action_id(const ApplicationView& view) {
  if (view.role == ViewRole::partial) return {};
  return (view.role == ViewRole::page ? "route." : "dialog.") + view.id;
}

std::string_view dialog_presentation_name(DialogPresentation presentation) {
  switch (presentation) {
    case DialogPresentation::host: return "host";
    case DialogPresentation::side_sheet: return "side_sheet";
    case DialogPresentation::bottom_sheet: return "bottom_sheet";
    case DialogPresentation::confirmation: return "confirmation";
  }
  return {};
}

bool valid_application_action_target(const ApplicationDesign& application, std::string_view action) {
  for (const std::string_view prefix : {"route.", "dialog."}) {
    if (!action.starts_with(prefix)) continue;
    const auto target = std::ranges::find(application.views, action.substr(prefix.size()), &ApplicationView::id);
    return target != application.views.end() && target->role ==
        (prefix == "route." ? ViewRole::page : ViewRole::dialog);
  }
  return true;
}

bool can_group_application_page(const ApplicationDesign& application, const ApplicationView& page,
                                const ApplicationView& destination) {
  return page.role == ViewRole::page && destination.role == ViewRole::page && page.id != destination.id &&
      destination.tab_group.empty() && !std::ranges::contains(application.views, page.id, &ApplicationView::tab_group);
}

bool rename_application_view(ApplicationDesign& application, std::string_view old_id, std::string_view new_id) {
  if (!valid_project_id(new_id) || std::ranges::contains(application.views, new_id, &ApplicationView::id)) return false;
  auto next = application;
  const auto view = std::ranges::find(next.views, old_id, &ApplicationView::id);
  if (view == next.views.end()) return false;
  const auto old_action = view_action_id(*view);
  view->id = new_id;
  const auto new_action = view_action_id(*view);
  if (next.initial_route == old_id) next.initial_route = new_id;
  const auto rename_action = [&](std::string& action) {
    if (action == old_action) action = new_action;
  };
  for (auto& owner : next.views) {
    if (owner.tab_group == old_id) owner.tab_group = new_id;
    if (view->role == ViewRole::partial) {
      for (auto& occurrence : owner.instances)
        if (occurrence.partial == old_id) occurrence.partial = new_id;
      continue;
    }
    rename_action(owner.dialog.confirm_action);
    rename_action(owner.dialog.cancel_action);
    for (auto& node : owner.document.nodes) {
      rename_action(node.action);
      rename_action(node.secondary_action);
      for (auto& span : node.spans) rename_action(span.action);
      if (view->role == ViewRole::page && node.kind == Kind::navigation_drawer) {
        for (auto& option : node.selection.options)
          if (option.route == old_id) option.route = new_id;
      }
    }
  }
  if (!old_action.empty())
    for (auto& shortcut : next.shortcuts) rename_action(shortcut.command);
  if (!valid_application(next)) return false;
  application = std::move(next);
  return true;
}

std::optional<Document> expand_view(const ApplicationDesign& application, const ApplicationView& view) {
  if (!valid_document(view.document)) return std::nullopt;
  auto result = view.document;
  std::set<std::string_view> active;
  std::set<NodeId> ids;
  for (const auto& node : result.nodes) ids.insert(node.id);
  if (!expand_instances(application, view, 0, 0, result, active, ids)) return std::nullopt;
  if (!ids.empty())
    result.next_id = std::max(result.next_id, static_cast<NodeId>(*ids.rbegin() + 1));
  return valid_document(result) ? std::optional(std::move(result)) : std::nullopt;
}

std::optional<ApplicationDesign> decode_application(std::string_view bytes, DesignReadIssue* issue) {
  if (issue) *issue = {};
  if (bytes.empty() || bytes.size() > maximum_document_bytes) return std::nullopt;
  try {
    const auto json = Json::parse(bytes, [](int depth, Json::parse_event_t, Json&) {
      if (depth > 9) throw std::invalid_argument("application nesting exceeds the limit");
      return true;
    });
    if (!json.is_object() || !json.at("application_version").is_number_integer()) return std::nullopt;
    const auto version = json.at("application_version");
    const bool has_about = json.contains("about");
    if ((version != 1 && version != 2 && version != 3 && version != 4) ||
        (version == 3 && !has_about) || (has_about && version < 3) || json.size() != (has_about ? 9 : 8) ||
        !json.at("views").is_array() || !json.at("shortcuts").is_array() ||
        json.at("views").size() > maximum_views || json.at("shortcuts").size() > maximum_application_shortcuts)
      return std::nullopt;

    ApplicationDesign application{json.at("id").get<std::string>(), json.at("name").get<std::string>(),
        json.at("version").get<std::string>(), json.at("summary").get<std::string>(),
        json.at("initial_route").get<std::string>(), {}, {}};
    if (has_about) {
      const auto& about = json.at("about");
      if (!about.is_object() || about.size() != 3 || !about.at("credits").is_array() ||
          about.at("credits").size() > PLAINROOT_TOOLKIT_ABOUT_MAX_CREDITS) return std::nullopt;
      application.about.title = about.at("title").get<std::string>();
      application.about.logo_resource = about.at("logo").get<std::string>();
      for (const auto& credit : about.at("credits")) {
        if (!credit.is_object() || credit.size() != 2) return std::nullopt;
        application.about.credits.push_back({credit.at("role").get<std::string>(), credit.at("name").get<std::string>()});
      }
    }
    for (const auto& entry : json.at("views")) {
      const bool navigation = entry.contains("navigation");
      const bool dialog = entry.contains("dialog");
      if (!entry.is_object() || entry.size() != 6u + navigation + dialog ||
          (navigation && version == 1) || (dialog && version != 4) || !entry.at("instances").is_array() ||
          !entry.at("parameters").is_array() || entry.at("instances").size() > maximum_nodes ||
          entry.at("parameters").size() > maximum_nodes) return std::nullopt;
      auto view_id = entry.at("id").get<std::string>();
      auto document = decode_document(entry.at("document").dump(), issue);
      if (!document) {
        if (issue && issue->node) issue->view = std::move(view_id);
        return std::nullopt;
      }
      ApplicationView view{std::move(view_id), entry.at("title").get<std::string>(),
          read_role(entry.at("role")), std::move(*document), {}, {}};
      if (navigation) {
        const auto& placement = entry.at("navigation");
        if (!placement.is_object() || placement.size() != 2 || view.role != ViewRole::page) return std::nullopt;
        view.destination_icon = placement.at("icon").get<std::string>();
        view.tab_group = placement.at("tab_group").get<std::string>();
      }
      if (dialog) view.dialog = read_dialog(entry.at("dialog"));
      for (const auto& record : entry.at("instances")) {
        if (!record.is_object() || record.size() != 5 || !record.at("overrides").is_object() ||
            record.at("overrides").size() > maximum_nodes) return std::nullopt;
        ViewInstance instance{id_field(record.at("id")), record.at("partial").get<std::string>(),
            id_field(record.at("parent"), true), id_field(record.at("before"), true), {}};
        for (const auto& [key, value] : record.at("overrides").items())
          instance.overrides.emplace(key, read_parameter(value));
        view.instances.push_back(std::move(instance));
      }
      for (const auto& parameter : entry.at("parameters")) {
        if (!parameter.is_object() || parameter.size() != 3) return std::nullopt;
        view.parameters.push_back({parameter.at("id").get<std::string>(), id_field(parameter.at("node")),
                                   parameter.at("property").get<std::string>()});
      }
      application.views.push_back(std::move(view));
    }
    for (const auto& shortcut : json.at("shortcuts")) {
      if (!shortcut.is_object() || shortcut.size() != 3) return std::nullopt;
      application.shortcuts.push_back({shortcut.at("scope").get<std::string>(),
          shortcut.at("command").get<std::string>(), shortcut.at("chord").get<std::string>()});
    }
    if (valid_application(application)) return application;
  } catch (const Json::exception&) {
  } catch (const std::invalid_argument&) {
  }
  return std::nullopt;
}

std::optional<std::string> encode_application(const ApplicationDesign& application) {
  if (!valid_application(application)) return std::nullopt;
  try {
    Json views = Json::array();
    unsigned version = 1;
    for (const auto& view : application.views) {
      const auto document = encode_document(view.document);
      if (!document) return std::nullopt;
      Json parameters = Json::array();
      for (const auto& parameter : view.parameters)
        parameters.push_back({{"id", parameter.id}, {"node", parameter.node}, {"property", parameter.property}});
      Json instances = Json::array();
      for (const auto& instance : view.instances) {
        Json overrides = Json::object();
        for (const auto& [key, value] : instance.overrides)
          std::visit([&](const auto& literal) { overrides[key] = literal; }, value);
        instances.push_back({{"id", instance.id}, {"partial", instance.partial}, {"parent", instance.parent},
                             {"before", instance.before}, {"overrides", std::move(overrides)}});
      }
      views.push_back({{"id", view.id}, {"title", view.title}, {"role", role_name(view.role)},
                       {"document", Json::parse(*document)}, {"instances", std::move(instances)},
                       {"parameters", std::move(parameters)}});
      if (!view.destination_icon.empty() || !view.tab_group.empty()) {
        version = std::max(version, 2u);
        views.back()["navigation"] = {{"icon", view.destination_icon}, {"tab_group", view.tab_group}};
      }
      const auto& dialog = view.dialog;
      if (dialog.presentation != DialogPresentation::host) {
        version = 4;
        auto& record = views.back()["dialog"];
        record["presentation"] = dialog_presentation_name(dialog.presentation);
        if (dialog.presentation == DialogPresentation::confirmation) {
          record["message"] = dialog.message;
          record["confirm_label"] = dialog.confirm_label;
          record["confirm_action"] = dialog.confirm_action;
          record["cancel_label"] = dialog.cancel_label;
          record["cancel_action"] = dialog.cancel_action;
        }
      }
    }
    Json shortcuts = Json::array();
    for (const auto& shortcut : application.shortcuts)
      shortcuts.push_back({{"scope", shortcut.scope}, {"command", shortcut.command}, {"chord", shortcut.chord}});
    auto json = Json{{"application_version", version}, {"id", application.id}, {"name", application.name},
        {"version", application.version}, {"summary", application.summary},
        {"initial_route", application.initial_route}, {"views", std::move(views)},
        {"shortcuts", std::move(shortcuts)}};
    const auto& about = application.about;
    if (!about.title.empty() || !about.logo_resource.empty() || !about.credits.empty()) {
      auto credits = Json::array();
      for (const auto& credit : about.credits) credits.push_back({{"role", credit.role}, {"name", credit.name}});
      json["application_version"] = std::max(version, 3u);
      json["about"] = {{"title", about.title}, {"logo", about.logo_resource}, {"credits", std::move(credits)}};
    }
    auto result = json.dump(2) + '\n';
    if (result.size() > maximum_document_bytes) {
      result = json.dump();
      if (result.size() < maximum_document_bytes) result += '\n';
    }
    if (result.size() <= maximum_document_bytes) return result;
  } catch (const Json::exception&) {
  }
  return std::nullopt;
}

}  // namespace plainroot::designer
