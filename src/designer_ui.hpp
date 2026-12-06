#pragma once

#include "cpp_import.hpp"
#include "design_document.hpp"
#include "application_design.hpp"
#include "layout_choices.hpp"
#include "live_preview.hpp"
#include "proposals.hpp"
#include "recovery_store.hpp"
#include "source_import.hpp"
#include "view_export.hpp"

#include <plainroot/toolkit/toolkit.h>
#include <plainroot/render/text.h>
#include <plainroot/ui/tree.h>

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace plainroot::designer {

class DesignerUi {
 public:
  DesignerUi(plainroot_ui_context* context, std::uint32_t text_direction, const char* language = "en");
  bool build();
  plainroot_toolkit_result_v1 set_window(plainroot_toolkit_window* window, plainroot_toolkit_application* application);
  void resize(float width);
  void open(std::string path);
  void enable_agent();
  void enable_recovery(bool offer_on_startup);
  std::string agent_message(std::string_view message);
  bool import_source(const std::string& project, const std::string& relative_view, ImportLanguage language);
  static int close_requested(void* data, plainroot_toolkit_window* window);

 private:
  enum class Command {
    new_document, open, open_settings_example, save, save_as, undo, redo, add_label, add_field, add_switch,
    add_button, add_markdown, add_row, add_column, add_padding, add_scroll, add_grid, add_responsive,
    add_slider, add_stepper, add_required_field, add_form_field, add_slot,
    add_workspace_tree, add_editor_pane, add_canvas, add_paragraph, add_text_area, add_dropdown,
    add_radio_group, add_list_box, add_button_group, add_search_field, add_password_field, add_code_block,
    add_progress_indicator,
    add_icon_button, add_toggle_icon_button, add_fab, add_extended_fab, add_split_button,
    add_assist_chip, add_filter_chip, add_suggestion_chip, add_input_chip,
    add_checkbox, add_card, add_callout, add_divider, add_horizontal_scroll, add_scroll_area,
    add_fixed_grid, add_wrap, add_adaptive_box,
    add_alignment, add_centered_row, add_overlay, add_toolbar, add_split_pane, add_tabs, add_tab_page,
    add_list, add_list_item, add_table, add_repeat, add_row_selection, add_navigation_drawer,
    add_app_bar, add_app_bar_action, add_menu_button, add_menu_item, add_menu_separator, add_submenu,
    add_pagination, add_carousel, add_view_switcher, add_disclosure,
    add_date_picker, add_time_picker, add_link, add_rich_text, add_image, add_icon,
    move_up, move_down, move_widget, apply_move, remove, duplicate_widget, wrap_widget, apply,
    discard_property_edits, export_source, export_blueprint,
    show_widget_code, reveal_code_widget, copy_code, compare_code, close_code_review, replace_code,
    apply_viewport, rotate_viewport, preview_below_breakpoint, preview_at_breakpoint, view_settings,
    inspect, inspect_outline, reveal_outline, open_palette,
    delete_component, close_sheet, show_problems,
    close_document, exit, about, new_application, application_settings, export_application,
    apply_application, preview_confirmation, set_initial_view, add_page, add_partial, add_dialog, add_parameter,
    insert_partial, assign_shortcut, apply_credit, remove_credit, review_remove_view, back_from_view_removal, remove_view,
    edit_instance, apply_instance, discard_instance, edit_definition,
    add_option, update_option, remove_option, move_option_up, move_option_down,
    add_span, remove_span, move_span_up, move_span_down,
    add_table_column, update_table_column, remove_table_column, move_table_column_up, move_table_column_down,
    choose_image_preview, clear_image_preview,
    import_lua_view, import_cpp_view, select_cpp_view, cancel_cpp_selection,
    show_import_report, previous_import_result, next_import_result,
    view_import_source, back_to_import_report, save_import_copy, save_import_code,
    review_proposal, accept_proposal, reject_proposal,
    show_recovery, restore_recovery, discard_recovery, close_recovery,
    count,
  };
  enum class Chooser {
    none, open, save, cpp, lua, compare_cpp, compare_lua, application, import_project, import_view, import_copy,
    import_code, image_preview, blueprint_png
  };
  enum class WorkWidth { compact, medium, wide };
  enum class WorkspaceView : std::uint32_t { preview, blueprint, code };
  enum class Sheet {
    closed, view_settings, properties, application, import_report, proposal, move, problems, view_removal, instance
  };

  static constexpr float workspace_inset = 12.0F;
  static constexpr float workspace_gap = 12.0F;
  static constexpr float widgets_panel_width = 304.0F;
  static constexpr float split_minimum_width = 400.0F;

  struct MenuAnchor {
    DesignerUi* owner = nullptr;
    plainroot_ui_widget* button = nullptr;
    plainroot_ui_widget* menu = nullptr;
    bool dismissing = false;
  };

  struct MenuChoice {
    DesignerUi* owner = nullptr;
    std::size_t index = 0;
  };

  struct Action {
    DesignerUi* self;
    Command command;
  };
  struct Property {
    plainroot_ui_widget* group = nullptr;
    plainroot_ui_widget* input = nullptr;
  };
  struct FieldProblem {
    Sheet sheet;
    std::string message;
  };
  struct Problem {
    enum class Destination { field, widget, code, application_export, import_export };
    Destination destination;
    std::string title;
    std::string message;
    plainroot_ui_widget* field = nullptr;
    Sheet sheet = Sheet::closed;
    NodeId node = 0;
  };
  using PropertyValue = std::variant<std::string, std::int32_t, bool>;
  using PropertyValues = std::map<const plainroot_ui_widget*, PropertyValue>;
  struct Insertion {
    NodeId parent = 0;
    NodeId before = 0;
    bool operator==(const Insertion&) const = default;
  };
  enum class Placement { before, inside, after, root_end };
  struct Drop {
    Insertion position;
    plainroot_ui_widget* indicator;
    plainroot_ui_widget* region;
    NodeId reference;
    Placement placement;
    bool horizontal;
    bool operator==(const Drop&) const = default;
  };
  struct Drag {
    Command command = Command::count;
    NodeId node = 0;
    float x = 0;
    float y = 0;
    bool moving = false;
    std::optional<Drop> drop;
  };
  struct ViewRename {
    std::string from;
    std::string to;
  };
  struct ProjectRevision {
    ApplicationDesign design;
    std::optional<ViewRename> rename;
  };
  struct ProjectSession {
    ApplicationDesign design;
    std::size_t current_view = 0;
    std::string saved;
    std::vector<ProjectRevision> undo;
    std::vector<ProjectRevision> redo;
    NodeId next_id = 1;
  };
  struct InstanceProperty {
    std::string id;
    std::string property;
    Parameter inherited;
    plainroot_ui_widget* override_switch = nullptr;
    Property field;
  };
  struct ImportSession {
    ImportReport report;
    std::string source;
    std::size_t result = 0;
    bool viewing_source = false;
  };
  struct CppImportSelection {
    std::vector<CppViewCandidate> views;
    std::string source;
    plainroot_ui_widget* panel;
    plainroot_ui_widget* list;
    std::optional<std::size_t> selected;
  };
  struct CodeReview {
    std::string path;
    std::string disk;
    bool replacement_available;
  };

  plainroot_ui_widget* button(Command command, std::string_view caption,
                            std::uint32_t style = PLAINROOT_UI_BUTTON_STYLE_TEXT);
  plainroot_ui_widget* icon_button(Command command, std::uint32_t icon, std::string_view name);
  bool add_property(plainroot_ui_widget* parent, Property& property, std::string_view caption,
                    std::uint32_t maximum, bool multiline = false);
  bool add_component_fields(plainroot_ui_widget* parent);
  bool add_picker_fields(plainroot_ui_widget* parent);
  void refresh_picker_fields(const Node& node);
  bool read_picker_fields(const Document& document, Node& node);
  bool add_rich_text_fields(plainroot_ui_widget* parent);
  bool add_media_fields(plainroot_ui_widget* parent);
  void refresh_media_fields(const Node& node);
  bool read_media_fields(Node& node);
  bool add_table_fields(plainroot_ui_widget* parent);
  void refresh_table_fields(const Node& node);
  bool read_table_fields(Node& node);
  bool add_repeat_fields(plainroot_ui_widget* parent);
  void refresh_repeat_fields(const Node& node);
  bool read_repeat_fields(const Document& document, Node& node);
  bool refresh_table_column_choices();
  void refresh_table_column_fields();
  bool read_table_column(std::vector<TableColumn>& columns);
  void edit_table_column(Command command);
  static void table_column_selected(void* data, plainroot_ui_widget* widget);
  void choose_image_preview();
  void clear_image_preview();
  void load_image_preview(std::string path);
  void reset_image_previews();
  void refresh_rich_text_fields(const Node& node);
  bool rebuild_span_choices();
  void show_span();
  bool read_span(std::vector<RichSpan>& spans);
  void edit_span(Command command);
  static void span_selected(void* data, plainroot_ui_widget* widget);
  bool add_bundled_icon_field(plainroot_ui_widget* parent, Property& field, std::string_view caption);
  bool add_appearance_field(plainroot_ui_widget* parent, Property& field,
                            std::string_view caption, std::span<const std::string_view> options);
  static void appearance_selected(void* data, plainroot_ui_widget* widget);
  bool build_selection_fields(plainroot_ui_widget* parent);
  void refresh_selection_fields(const Node& node);
  bool refresh_option_choices();
  void refresh_option_fields();
  bool read_option_fields(SelectionProperties& result, std::int32_t& selected);
  void edit_selection_option(Command command);
  static void dropdown_option_selected(void* data, plainroot_ui_widget* widget);
  bool build_project_settings(plainroot_ui_widget* parent);
  bool build_view_removal(plainroot_ui_widget* parent);
  bool build_instance_properties(plainroot_ui_widget* parent);
  bool refresh_instance_properties(const ViewInstance& instance);
  void inspect_instance();
  void edit_instance_definition();
  void apply_instance_properties();
  std::optional<std::map<std::string, Parameter>> read_instance_properties(Property* invalid = nullptr) const;
  bool has_instance_draft() const;
  static void instance_override_toggled(void* data, plainroot_ui_widget* widget);
  bool refresh_project_picker();
  void load_project(ApplicationDesign project, bool saved);
  void new_application();
  void refresh_project_fields();
  bool refresh_destination_fields(const ApplicationDesign& application, const ApplicationView& page);
  bool build_dialog_presentation();
  void refresh_dialog_fields(const ApplicationView& view);
  void show_confirmation_fields(bool visible);
  static void dialog_presentation_changed(void* data, plainroot_ui_widget* widget);
  bool read_dialog_settings(const ApplicationDesign& application, ApplicationView& view, bool preview = false);
  void preview_confirmation();
  bool build_shortcut_choices();
  bool refresh_shortcut_picker(const ApplicationDesign& application);
  static void project_shortcut_selected(void* data, plainroot_ui_widget* widget);
  bool assign_project_shortcut(ApplicationDesign& application);
  bool refresh_about_credits(const ApplicationAbout& about);
  void select_about_credit(const ApplicationAbout& about, std::size_t index);
  static void project_credit_selected(void* data, plainroot_ui_widget* widget);
  bool edit_about_credit(ApplicationAbout& about, bool remove);
  void review_view_removal();
  void remove_project_view();
  void remove_view_instance(const ViewInstance& instance);
  void restore_project_view(std::string_view id);
  void edit_project(Command command);
  bool commit_project(ApplicationDesign project, std::optional<ViewRename> rename = std::nullopt);
  void push_project_revision(std::vector<ProjectRevision>& history, std::optional<ViewRename> rename);
  bool restore_project(bool undo);
  bool commit_design(Document document);
  bool can_commit_design(const Document& document) const;
  NodeId next_node_id() const;
  std::optional<std::string> encode_current() const;
  bool read_component_fields(Document& document, Node& node);
  void refresh_component_fields(const Node& node);
  bool refresh_initial_page(const Node& node);
  bool refresh_child_choice(Property& field, const Node& node, std::string_view title,
                            std::string_view fallback, NodeId value, std::optional<Kind> filter = {});
  bool field_error(const Property& field, std::string_view message);
  void set_field_error(const Property& field, std::string_view message);
  void clear_field_errors(Sheet sheet);
  bool build_palette_item(plainroot_ui_widget* parent, Command command, std::string_view caption,
                          std::string_view description);
  bool build_blueprint_outline(plainroot_ui_widget* parent);
  bool build_app_bar(plainroot_ui_widget* parent);
  bool add_menu_anchor(plainroot_ui_widget* parent, MenuAnchor& anchor, std::string_view name,
                       std::uint32_t icon = 0);
  bool add_menu_item(MenuAnchor& anchor, Command command, std::string_view name);
  bool menu_open() const;
  void update_menu_state();
  plainroot_toolkit_result_v1 register_shortcuts();
  void show_about();
  bool build_start_panel(plainroot_ui_widget* parent);
  bool build_side_sheet(plainroot_ui_widget* parent);
  bool build_import_report(plainroot_ui_widget* parent);
  bool show_cpp_import_choices(std::vector<CppViewCandidate> views, std::string source);
  void finish_cpp_import_choice(bool import);
  static void cpp_import_choices_closed(void* data, plainroot_toolkit_window* window,
                                        plainroot_toolkit_sheet_dismiss_reason_v1 reason);
  bool apply_import(ImportedView view, std::string source, ImportLanguage language);
  bool build_proposal_review(plainroot_ui_widget* parent);
  bool build_move_panel(plainroot_ui_widget* parent);
  void show_move_panel();
  void apply_move();
  void sync_agent_document(bool opened = false);
  std::optional<Document> render_proposal(const Document& document) const;
  void review_proposal();
  void decide_proposal(bool accept);
  void restore_proposal_preview();
  void show_import_report();
  void refresh_import_report();
  void follow_import_selection(NodeId id);
  void step_import_result(bool next);
  void show_import_source(bool visible);
  void write_import_copy(std::string_view parent, ImportBundleContents contents);
  bool build_component_actions(plainroot_ui_widget* parent);
  bool build_workspace(plainroot_ui_widget* parent);
  bool build_workspace_toolbar(plainroot_ui_widget* parent);
  bool build_viewport_controls(plainroot_ui_widget* parent);
  bool build_source_controls(plainroot_ui_widget* parent);
  bool build_viewport(plainroot_ui_widget* parent);
  void close_viewport_menus();
  void update_viewport();
  void export_blueprint();
  std::vector<NodeId> blueprint_widgets_at(float x, float y) const;
  static int render_blueprint(void* data, const plainroot_ui_rect_v1* bounds,
      const plainroot_ui_theme_v1* theme, plainroot_render_command_list_v2* commands);
  void update_responsive_indicator();
  std::pair<unsigned, unsigned> viewport_size() const;
  void apply_viewport();
  void set_custom_viewport(unsigned width, unsigned height);
  void preview_breakpoint(bool below);
  void update_panes();
  void update_workspace_views();
  bool split_fits() const;
  bool place_sheet_in_preview(bool in_preview);
  bool widgets_visible() const;
  bool workspace_visible() const;
  bool preview_visible() const;
  bool blueprint_visible() const;
  bool switch_to_preview();
  void open_palette();
  void set_widgets_visible(bool visible);
  void inspect_outline();
  void reveal_outline();
  void focus_inspected_row();
  void update_outline_selection();
  void show_sheet(Sheet page);
  void dismiss_sheet(bool restore_focus = true);
  bool refresh_problems();
  void refresh_preview_problems(const Document& rendered);
  void show_problem(Problem problem);
  void show_draft_problem(std::string_view message);
  void show_export_problem(std::string_view message, Problem::Destination destination = Problem::Destination::code);
  void clear_document_problems();
  static void activate_problem(void* data, plainroot_ui_widget* row);
  void update_component_actions();
  void update_title();
  void load_window_icon();
  void toggle_floating_mode();
  void select_workspace_view(WorkspaceView view);
  bool refresh();
  bool refresh_source();
  bool build_code_page(plainroot_ui_widget* page);
  void copy_generated_code();
  void show_code_review(std::string_view path, std::string disk, bool for_export);
  void close_code_review(bool restore_focus = true);
  void replace_reviewed_code();
  static plainroot_ui_result_v1 code_review_input(void* data, plainroot_ui_widget* widget,
      const plainroot_ui_event_v1* event, std::uint8_t* handled);
  bool show_selected_code_range();
  bool focus_code_pane();
  void show_widget_code();
  void reveal_code_widget();
  const std::vector<NodeSourceRange>& code_ranges() const;
  const ViewInstance* find_instance(NodeId id) const;
  void refresh_inspector();
  PropertyValues read_property_values() const;
  void note_clean_property(const Property& field);
  bool has_property_draft() const;
  bool finish_property_edit_first();
  void discard_property_draft();
  void confirm_property_discard(std::function<void()> continuation);
  void status(std::string_view message);
  bool persist_recovery();
  void forget_recovery(bool discard = false);
  void show_recovery(bool quiet = false);
  void choose_recovery(Command command);
  void restore_recovery(std::string_view id);
  void confirm_recovery_discard();
  static void recovery_closed(void* data, plainroot_toolkit_window*, plainroot_toolkit_sheet_dismiss_reason_v1);
  void run(Command command);
  Insertion insertion_for_selection() const;
  Insertion insertion_at(const Node& target, Placement placement) const;
  bool valid_placement(NodeId source, Command command, Insertion position) const;
  std::optional<Document> plan_widget(Command command, Insertion position, NodeId& selected,
                                      std::string_view& error, bool exact = false) const;
  static int render_drop_marker(void* data, const plainroot_ui_rect_v1* bounds,
      const plainroot_ui_theme_v1* theme, plainroot_render_command_list_v2* commands);
  void add_widget(Command command, Insertion position);
  bool select_node(NodeId id);
  void select_preview_node(NodeId id, bool focus_actions = false);
  void move_node(NodeId id, Insertion position);
  std::optional<Drop> drop_at(float x, float y) const;
  void set_drop(std::optional<Drop> target);
  void cancel_drag();
  void apply();
  void edit_order(Command command);
  void edit_structure(Command command);
  const Node* selected_node() const;

  bool dirty() const;
  bool has_unsaved_changes() const;
  void reset_document(bool open);
  void replace_document(Document design, bool open);
  void open_settings_example();
  void confirm_discard(Command continuation);
  void confirm_discard_action(const char* title, const char* message, const char* cancel,
                              std::function<void(bool)> continuation);
  void switch_project_view(std::size_t view);
  void choose_import(ImportLanguage language);
  void choose(Chooser action);
  void save_to(std::string path, bool compare_saved);
  void export_to(std::string_view path, Chooser target);
  void export_application_to(std::string_view parent);

  static void activated(void* data, plainroot_ui_widget* widget);
  static void open_menu(void* data, plainroot_ui_widget* widget);
  static plainroot_ui_result_v1 menu_input(void* data, plainroot_ui_widget* widget,
      const plainroot_ui_event_v1* event, std::uint8_t* handled);
  static void outline_event(void* data, plainroot_ui_widget* tree, const plainroot_ui_tree_event_v1* event);
  static void view_selected(void* data, plainroot_ui_widget* widget);
  static void compact_view_selected(void* data, plainroot_ui_widget* widget);
  static void source_selected(void* data, plainroot_ui_widget* widget);
  static void split_preview_toggled(void* data, plainroot_ui_widget* widget);
  static void panel_toggled(void* data, plainroot_ui_widget* widget);
  static void palette_changed(void* data, plainroot_ui_widget* widget);
  static void palette_activated(void* data, plainroot_ui_widget* widget);
  static int render_measurements(void* data, const plainroot_ui_rect_v1* bounds,
      const plainroot_ui_theme_v1* theme, plainroot_render_command_list_v2* commands);
  static void project_view_selected(void* data, plainroot_ui_widget* widget);
  static void outlines_changed(void* data, plainroot_ui_widget* widget);
  static plainroot_ui_result_v1 overlay_input(void* data, plainroot_ui_widget* widget,
      const plainroot_ui_event_v1* event, std::uint8_t* handled);
  static void preset_selected(void* data, plainroot_ui_widget* widget);
  static void zoom_selected(void* data, plainroot_ui_widget* widget);
  static plainroot_ui_result_v1 drag_input(void* data, plainroot_ui_widget* widget,
                                           const plainroot_ui_event_v1* event, std::uint8_t* handled);
  static void discard(void* data, plainroot_toolkit_window* window);
  static void dialog_closed(void* data, plainroot_toolkit_window* window,
                            plainroot_toolkit_dialog_dismiss_reason_v1 reason);
  static void chooser_closed(void* data, plainroot_toolkit_window* window,
                             plainroot_toolkit_file_chooser_result_v1 result,
                             const plainroot_toolkit_file_selection_v1* selections,
                             std::uint32_t count, const char* message);

  plainroot_ui_context* context_;
  std::uint32_t text_direction_;
  plainroot_toolkit_window* window_ = nullptr;
  plainroot_toolkit_application* application_ = nullptr;
  std::unique_ptr<plainroot_toolkit_app_bar, decltype(&plainroot_toolkit_app_bar_destroy)>
      app_bar_{nullptr, plainroot_toolkit_app_bar_destroy};
  MenuAnchor file_menu_;
  MenuAnchor edit_menu_;
  MenuAnchor help_menu_;
  MenuAnchor viewport_menu_;
  MenuAnchor zoom_menu_;
  std::array<MenuChoice, 4> viewport_presets_{};
  std::array<MenuChoice, 8> zoom_presets_{};
  std::array<Action, static_cast<std::size_t>(Command::count)> actions_{};
  std::array<plainroot_ui_widget*, static_cast<std::size_t>(Command::count)> buttons_{};
  plainroot_ui_widget* status_ = nullptr;
  plainroot_ui_widget* work_ = nullptr;
  plainroot_ui_widget* empty_state_ = nullptr;
  plainroot_ui_widget* workspace_column_ = nullptr;
  plainroot_ui_widget* viewport_tools_ = nullptr;
  plainroot_ui_widget* blueprint_export_ = nullptr;
  plainroot_ui_widget* source_tools_ = nullptr;
  plainroot_ui_widget* split_preview_toggle_ = nullptr;
  plainroot_ui_widget* view_switcher_ = nullptr;
  plainroot_ui_widget* view_modes_ = nullptr;
  plainroot_ui_widget* compact_view_modes_ = nullptr;
  plainroot_ui_widget* undo_action_ = nullptr;
  plainroot_ui_widget* redo_action_ = nullptr;
  std::string hyprctl_;
  plainroot_ui_widget* start_toggle_ = nullptr;
  plainroot_ui_widget* start_panel_ = nullptr;
  struct PaletteItem {
    plainroot_ui_widget* widget;
    std::string caption;
  };
  struct PaletteGroup {
    plainroot_ui_widget* section;
    std::string title;
    std::vector<PaletteItem> items;
  };
  std::vector<PaletteGroup> palette_groups_;
  plainroot_ui_widget* palette_search_ = nullptr;
  plainroot_ui_widget* palette_scroll_ = nullptr;
  plainroot_ui_widget* palette_empty_ = nullptr;
  plainroot_ui_widget* insertion_hint_ = nullptr;
  plainroot_ui_widget* add_first_ = nullptr;
  plainroot_ui_widget* project_bar_ = nullptr;
  plainroot_ui_widget* project_picker_host_ = nullptr;
  plainroot_ui_widget* project_picker_ = nullptr;
  plainroot_ui_widget* project_settings_ = nullptr;
  plainroot_ui_widget* view_removal_ = nullptr;
  plainroot_ui_widget* view_removal_details_ = nullptr;
  plainroot_ui_widget* view_removal_report_ = nullptr;
  plainroot_ui_widget* instance_panel_ = nullptr;
  plainroot_ui_widget* instance_fields_host_ = nullptr;
  plainroot_ui_widget* instance_fields_box_ = nullptr;
  std::vector<InstanceProperty> instance_fields_;
  NodeId instance_for_edit_ = 0;
  plainroot_ui_widget* workspace_ = nullptr;
  plainroot_ui_widget* single_pane_ = nullptr;
  plainroot_ui_widget* split_pane_ = nullptr;
  plainroot_ui_widget* split_preview_host_ = nullptr;
  plainroot_ui_widget* split_code_host_ = nullptr;
  plainroot_ui_widget* preview_pane_ = nullptr;
  plainroot_ui_widget* code_pane_ = nullptr;
  plainroot_ui_widget* preview_sheet_host_ = nullptr;
  plainroot_ui_widget* blueprint_outline_ = nullptr;
  plainroot_ui_widget* drop_marker_ = nullptr;
  plainroot_ui_widget* responsive_indicator_ = nullptr;
  plainroot_ui_widget* responsive_branch_ = nullptr;
  plainroot_ui_widget* responsive_name_ = nullptr;
  plainroot_ui_widget* breakpoint_menu_separator_ = nullptr;
  plainroot_ui_widget* custom_viewport_item_ = nullptr;
  plainroot_ui_widget* reveal_outline_slot_ = nullptr;
  bool responsive_selection_hidden_ = false;
  plainroot_ui_widget* measurement_widget_ = nullptr;
  std::string measurement_description_;
  std::unique_ptr<plainroot_render_text_context, decltype(&plainroot_render_text_context_destroy)>
      measurement_font_{nullptr, plainroot_render_text_context_destroy};
  plainroot_ui_widget* outline_host_ = nullptr;
  plainroot_ui_widget* outline_path_ = nullptr;
  plainroot_ui_widget* outline_scroll_ = nullptr;
  plainroot_ui_widget* outline_ = nullptr;
  plainroot_ui_widget* sheet_surface_ = nullptr;
  plainroot_ui_widget* sheet_anchor_ = nullptr;
  plainroot_ui_widget* sheet_parent_ = nullptr;
  plainroot_ui_widget* sheet_title_ = nullptr;
  plainroot_ui_widget* sheet_scroll_ = nullptr;
  plainroot_ui_widget* sheet_body_padding_ = nullptr;
  plainroot_ui_widget* view_settings_ = nullptr;
  plainroot_ui_widget* import_panel_ = nullptr;
  plainroot_ui_widget* import_details_ = nullptr;
  plainroot_ui_widget* import_identity_ = nullptr;
  plainroot_ui_widget* import_reasons_host_ = nullptr;
  plainroot_ui_widget* import_reasons_ = nullptr;
  plainroot_ui_widget* import_source_panel_ = nullptr;
  plainroot_ui_widget* import_source_path_ = nullptr;
  plainroot_ui_widget* import_source_title_ = nullptr;
  plainroot_ui_widget* import_source_host_ = nullptr;
  plainroot_ui_widget* import_excerpt_ = nullptr;
  plainroot_ui_widget* import_excerpt_limit_ = nullptr;
  plainroot_ui_widget* proposal_review_ = nullptr;
  plainroot_ui_widget* proposal_preview_title_ = nullptr;
  plainroot_ui_widget* proposal_diff_host_ = nullptr;
  plainroot_ui_widget* proposal_diff_ = nullptr;
  plainroot_ui_widget* move_panel_ = nullptr;
  plainroot_ui_widget* move_picker_host_ = nullptr;
  plainroot_ui_widget* move_picker_ = nullptr;
  plainroot_ui_widget* move_name_ = nullptr;
  NodeId moving_node_ = 0;
  std::vector<Insertion> move_destinations_;
  plainroot_ui_widget* outlines_ = nullptr;
  plainroot_ui_widget* properties_ = nullptr;
  plainroot_ui_widget* property_widget_name_ = nullptr;
  PropertyValues applied_properties_;
  NodeId property_widget_ = 0;
  std::map<plainroot_ui_widget*, FieldProblem> field_problems_;
  std::optional<Problem> draft_problem_;
  std::vector<Problem> preview_problems_;
  std::optional<Problem> export_problem_;
  plainroot_ui_widget* problems_host_ = nullptr;
  plainroot_ui_widget* problems_list_ = nullptr;
  plainroot_ui_widget* first_problem_ = nullptr;
  std::map<plainroot_ui_widget*, Problem> problem_actions_;
  plainroot_ui_widget* component_actions_ = nullptr;
  Property caption_;
  Property sample_;
  Property multiline_;
  Property placeholder_;
  Property markdown_;
  Property form_description_, form_input_type_, previous_label_, next_label_;
  Property picker_binding_, picker_value_, picker_today_;
  Property picker_calendar_, picker_first_weekday_, picker_hours_, picker_mode_;
  std::array<Property, 2> picker_limits_{};
  std::array<Property, 4> picker_labels_{};
  plainroot_ui_widget* rich_text_fields_ = nullptr;
  Property span_choice_, span_text_, span_style_, span_action_;
  std::vector<RichSpan> span_draft_;
  Property image_resource_, image_fit_, icon_color_;
  plainroot_ui_widget* decorative_ = nullptr;
  std::string pending_image_resource_;
  std::size_t selected_span_ = 0;
  Property action_name_, secondary_action_;
  Property typography_;
  Property type_size_;
  Property submit_action_;
  Property button_style_;
  Property card_variant_;
  Property list_item_variant_;
  plainroot_ui_widget* table_fields_ = nullptr;
  Property table_collection_;
  Property table_key_type_;
  Property table_column_choice_;
  Property table_field_;
  Property table_header_;
  Property table_weight_;
  Property table_sample_;
  Property repeat_collection_;
  Property repeat_key_type_;
  Property repeat_model_field_;
  std::vector<TableColumn> table_columns_;
  std::size_t table_column_index_ = 0;
  Property callout_tone_;
  Property divider_orientation_;
  Property progress_shape_;
  Property progress_key_;
  Property icon_;
  Property fab_size_;
  Property tooltip_text_;
  Property tooltip_support_;
  Property badge_description_;
  Property badge_label_;
  std::array<Property, integer_properties.size()> integer_fields_{};
  std::array<Property, layout_choices.size()> layout_fields_{};
  Property initial_tab_{};
  Property initial_page_{};
  Property page_key_{};
  Property header_action_{};
  Property leading_action_{};
  std::array<Property, 4> numeric_fields_{};
  Property numeric_key_;
  Property required_message_;
  Property slot_name_;
  Property slot_preview_;
  Property slot_sample_;
  plainroot_ui_widget* selection_fields_ = nullptr;
  Property initial_option_, edit_option_, option_label_, option_value_, option_icon_, option_route_;
  plainroot_ui_widget* compact_drawer_ = nullptr;
  SelectionProperties selection_draft_;
  std::int32_t edited_option_ = 0;
  Property app_id_, app_name_, app_version_, app_summary_, view_title_, current_view_id_, new_view_id_, new_view_title_;
  Property destination_icon_, tab_group_;
  Property dialog_presentation_, confirmation_message_, confirm_label_, confirm_action_, cancel_label_, cancel_action_;
  Property partial_id_, parameter_id_, parameter_property_, override_value_;
  Property shortcut_picker_, shortcut_scope_, shortcut_command_, shortcut_chord_;
  Property about_title_, about_logo_, credit_picker_, credit_role_, credit_name_;
  std::size_t selected_credit_ = 0;
  plainroot_ui_widget* checked_ = nullptr;
  plainroot_ui_widget* selection_indicator_ = nullptr;
  plainroot_ui_widget* initially_expanded_ = nullptr;
  plainroot_ui_widget* action_enabled_ = nullptr;
  plainroot_ui_widget* code_host_ = nullptr;
  plainroot_ui_widget* code_ = nullptr;
  plainroot_ui_widget* source_panel_ = nullptr;
  plainroot_ui_widget* code_review_panel_ = nullptr;
  plainroot_ui_widget* code_review_path_ = nullptr;
  plainroot_ui_widget* code_review_note_ = nullptr;
  plainroot_ui_widget* code_review_host_ = nullptr;
  plainroot_ui_widget* code_review_block_ = nullptr;
  std::optional<CodeReview> code_review_;
  plainroot_ui_widget* stage_ = nullptr;
  plainroot_ui_widget* preview_page_ = nullptr;
  plainroot_ui_widget* dimensions_ = nullptr;
  plainroot_ui_widget* custom_ = nullptr;
  Property custom_width_;
  Property custom_height_;

  History history_;
  Proposals proposals_;
  std::string review_request_;
  std::string agent_view_;
  bool agent_enabled_ = false;
  bool agent_changed_ = false;
  bool proposal_preview_ready_ = false;
  std::optional<ProjectSession> project_;
  std::optional<ImportSession> imported_;
  std::optional<CppImportSelection> cpp_import_selection_;
  LivePreview preview_;
  std::vector<DesignWidget> outline_items_;
  std::set<NodeId> outline_collapsed_;
  Drag drag_;
  ViewSources sources_;
  std::map<NodeId, NodeId> code_outline_nodes_;
  Document saved_document_;
  std::string saved_bytes_;
  std::optional<RecoveryStore> recovery_store_;
  std::optional<RecoveryLease> recovery_lease_;
  std::optional<RecoveryDraft> last_recovery_;
  std::vector<RecoveryEntry> recovery_entries_;
  std::string recovery_choice_;
  Command recovery_action_ = Command::close_recovery;
  plainroot_ui_widget* recovery_panel_ = nullptr;
  plainroot_ui_widget* recovery_picker_ = nullptr;
  plainroot_ui_widget* recovery_error_ = nullptr;
  bool retain_recovery_ = false;
  std::string path_;
  std::string status_text_;
  NodeId selection_ = 0;
  NodeId action_selection_ = 0;
  NodeId inspect_origin_ = 0;
  std::uint32_t custom_short_ = 480;
  std::uint32_t custom_long_ = 800;
  std::size_t preset_ = 0;
  bool landscape_ = false;
  bool editing_viewport_ = false;
  bool document_open_ = false;
  WorkWidth work_width_ = WorkWidth::wide;
  WorkspaceView workspace_view_ = WorkspaceView::preview;
  float window_width_ = 1200.0F;
  bool start_expanded_ = true;
  bool narrow_widgets_ = false;
  bool split_preview_enabled_ = true;
  bool split_active_ = false;
  Sheet sheet_ = Sheet::closed;
  bool updating_outline_ = false;
  bool show_lua_ = false;
  bool discard_confirmed_ = false;
  std::function<void(bool)> after_discard_;
  Chooser chooser_ = Chooser::none;
  std::vector<std::byte> pending_blueprint_png_;
  ImportLanguage import_language_ = ImportLanguage::lua;
  std::string chosen_import_project_;
};

}  // namespace plainroot::designer
