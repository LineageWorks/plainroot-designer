project(
  'plainroot-designer',
  'cpp',
  version: '0.1.0',
  license: 'GPL-3.0-or-later',
  license_files: ['LICENSE'],
  meson_version: '>= 1.3.0',
  default_options: ['cpp_std=c++23', 'warning_level=3'],
)

toolkit_dep = dependency('plainroot-toolkit', version: '>= 0.25.0', method: 'pkg-config')
ui_dep = dependency('plainroot-ui', version: '>= 0.47.0', method: 'pkg-config')
render_dep = dependency('plainroot-render', method: 'pkg-config')
image_dep = dependency('plainroot-image', version: '>= 0.5.0', method: 'pkg-config')
cairo_dep = dependency('cairo', method: 'pkg-config')
core_dep = dependency('plainroot-core', method: 'pkg-config')
source_dep = dependency('plainroot-source', version: '>= 0.1.2', method: 'pkg-config')
glib_dep = dependency('glib-2.0', method: 'pkg-config')
gio_dep = dependency('gio-2.0', method: 'pkg-config')
i18n_dep = dependency('plainroot-i18n', method: 'pkg-config')
json_dep = dependency('nlohmann_json', method: 'pkg-config')
icu_dep = dependency('icu-uc', method: 'pkg-config')
markdown_dep = dependency('plainroot-ui-mdviewer', method: 'pkg-config', required: false)
cpp_import = get_option('cxx_view_import')
tree_sitter = dependency('tree-sitter', version: '>= 0.25', method: 'pkg-config', required: cpp_import)
cpp_grammar = dependency('tree-sitter-cpp', version: '>= 0.23', method: 'pkg-config', required: cpp_import)
cpp_import_deps = []
cpp_import_flags = []
cpp_import_sources = []
if tree_sitter.found() and cpp_grammar.found()
  cpp_import_deps = [tree_sitter, cpp_grammar]
  cpp_import_flags = ['-DDESIGNER_WITH_CPP_IMPORT']
  cpp_import_sources = ['src/cpp_widget_recovery.cpp']
endif

designer_include = include_directories('src')
design_library = static_library(
  'designer-document',
  [
    'src/application_design.cpp',
    'src/cpp_import.cpp',
    'src/design_document.cpp',
    'src/lua_import.cpp',
    'src/lua_literals.cpp',
    'src/mcp.cpp',
    'src/picker_properties.cpp',
    'src/proposals.cpp',
    'src/source_import.cpp',
    'src/view_export.cpp',
  ] + cpp_import_sources,
  dependencies: [json_dep, toolkit_dep, ui_dep] + cpp_import_deps,
  cpp_args: cpp_import_flags,
)
design_dep = declare_dependency(link_with: design_library, include_directories: designer_include,
  dependencies: [toolkit_dep, ui_dep] + cpp_import_deps)

document_test = executable('designer-document-test', 'tests/document_test.cpp',
  dependencies: design_dep,
)
test('designer document and deterministic exports', document_test)
proposal_test = executable('designer-proposal-test', 'tests/proposals_test.cpp',
  dependencies: [design_dep, json_dep],
)
test('designer MCP proposal transactions', proposal_test)

designer_deps = [design_dep, toolkit_dep, ui_dep, core_dep, source_dep, i18n_dep, icu_dep, image_dep, render_dep, glib_dep, gio_dep, cairo_dep]
designer_args = []
if markdown_dep.found()
  designer_deps += markdown_dep
  designer_args += '-DDESIGNER_WITH_MARKDOWN'
endif

settings_example = configure_file(
  input: 'src/settings_example.hpp.in',
  output: 'settings_example.hpp',
  configuration: {'SETTINGS_EXAMPLE': import('fs').read('tests/settings.json')},
)
designer_ui = static_library('designer-ui', [
  settings_example,
  'src/builtin_widgets.cpp',
  'src/generated_export.cpp',
  'src/designer_blueprint.cpp',
  'src/chrome_preview.cpp',
  'src/design_files.cpp',
  'src/designer_drag.cpp',
  'src/designer_dropdown.cpp',
  'src/designer_files.cpp',
  'src/designer_import.cpp',
  'src/designer_layout.cpp',
  'src/designer_menu.cpp',
  'src/designer_media.cpp',
  'src/designer_palette.cpp',
  'src/designer_pickers.cpp',
  'src/designer_problems.cpp',
  'src/designer_project.cpp',
  'src/designer_proposals.cpp',
  'src/designer_recovery.cpp',
  'src/designer_rich_text.cpp',
  'src/designer_table.cpp',
  'src/designer_repeat.cpp',
  'src/designer_sheet.cpp',
  'src/designer_source.cpp',
  'src/designer_inspector.cpp',
  'src/designer_ui.cpp',
  'src/designer_viewport.cpp',
  'src/export_messages.cpp',
  'src/live_preview.cpp',
  'src/mcp_local.cpp',
  'src/preview_image.cpp',
  'src/recovery_store.cpp',
  'src/source_diff.cpp',
], dependencies: designer_deps, cpp_args: designer_args)
designer_ui_dep = declare_dependency(link_with: designer_ui, dependencies: designer_deps)
recovery_test = executable('designer-recovery-test', 'tests/recovery_store_test.cpp',
  dependencies: designer_ui_dep,
)
test('designer crash recovery records', recovery_test)
source_export_test = executable('designer-source-export-test', 'tests/source_export_test.cpp',
  dependencies: designer_ui_dep,
)
test('designer compares and replaces single-view exports', source_export_test)
designer = executable('plainroot-designer', 'src/main.cpp',
  dependencies: designer_ui_dep, install: true,
  cpp_args: ['-DPLAINROOT_DESIGNER_VERSION="@0@"'.format(meson.project_version())],
)
install_data('data/org.plainroot.designer.desktop',
  install_dir: get_option('datadir') / 'applications',
)
workflow_test = executable('designer-workflow-test', 'tests/design_workflow_test.cpp',
  dependencies: designer_ui_dep, cpp_args: designer_args,
)
test('designer author preview save and reopen', workflow_test,
  args: files('tests/application.json', 'tests/settings.json'), timeout: 90)
python = import('python').find_installation()
test('designer rejects unsupported exports', python,
  args: [files('tests/export_diagnostics_test.py'), designer, files('tests/application.json')])
export_race = shared_module('designer-export-race', 'tests/application_export_race.cpp',
  dependencies: meson.get_compiler('cpp').find_library('dl'))
test('designer manages application exports', python,
  args: [files('tests/application_export_test.py'), designer, files('tests/application.json'), export_race])
test('designer preserves a concurrent single-view edit', source_export_test,
  args: ['--concurrent-edit'], depends: export_race, env: ['LD_PRELOAD=' + export_race.full_path()])
test('designer static Lua source import', python,
  args: [files('tests/import_lua_test.py'), designer,
    files('tests/selection.json', 'tests/field_variants.json', 'tests/code_block.json', 'tests/progress.json',
      'tests/attachments.json', 'tests/icon_actions.json', 'tests/form_fields.json', 'tests/paging.json', 'tests/chips.json',
      'tests/date_time.json', 'tests/rich_text.json', 'tests/media.json', 'tests/list.json', 'tests/table.json',
      'tests/repeat.json', 'tests/navigation_drawer.json', 'tests/chrome.json')])
cpp_import_test_mode = cpp_import_deps.length() == 2 ? 'enabled' : 'unavailable'
test('designer static C++ source import', python,
  args: [files('tests/import_cpp_test.py'), designer, cpp_import_test_mode,
    files('tests/settings.json', 'tests/content.json', 'tests/shell_layout.json',
      'tests/tabs.json', 'tests/switcher.json', 'tests/disclosure.json',
      'tests/selection.json', 'tests/field_variants.json', 'tests/code_block.json', 'tests/progress.json',
      'tests/attachments.json', 'tests/icon_actions.json', 'tests/form_fields.json', 'tests/paging.json', 'tests/chips.json',
      'tests/date_time.json', 'tests/rich_text.json', 'tests/media.json', 'tests/list.json', 'tests/table.json',
      'tests/repeat.json', 'tests/navigation_drawer.json', 'tests/chrome.json')])

subdir('po')

generated_cpp = custom_target('generated C++ test view',
  input: 'tests/settings.json', output: 'generated_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
generated_lua = custom_target('generated Lua test view',
  input: 'tests/settings.json', output: 'generated_view.ui.lua',
  command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  build_by_default: true,
)
lua_dep = dependency('plainroot-toolkit-lua', version: '>= 0.9.28', method: 'pkg-config',
  required: get_option('lua_export_tests'))
host_deps = [toolkit_dep, ui_dep]
host_flags = []
host_args = []
if lua_dep.found()
  host_deps += lua_dep
  host_flags += '-DTEST_LUA_EXPORT'
  host_args += generated_lua
endif
generated_test = executable('designer-generated-view-test',
  ['tests/generated_view_test.cpp', generated_cpp], dependencies: host_deps,
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated view hosts', generated_test, args: host_args)

nested_cpp = custom_target('nested C++ test view',
  input: 'tests/nested.json', output: 'nested_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
nested_args = []
if lua_dep.found()
  nested_args += custom_target('nested Lua test view',
    input: 'tests/nested.json', output: 'nested_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
nested_test = executable('designer-nested-view-test',
  ['tests/nested_view_test.cpp', nested_cpp], dependencies: host_deps,
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated responsive layouts', nested_test, args: nested_args)

content_cpp = custom_target('content C++ test view',
  input: 'tests/content.json', output: 'content_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
content_args = []
if lua_dep.found()
  content_args += custom_target('content Lua test view',
    input: 'tests/content.json', output: 'content_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
content_test = executable('designer-content-view-test',
  ['tests/content_view_test.cpp', content_cpp], dependencies: host_deps + [render_dep],
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated content and dropdown', content_test, args: content_args)

scroll_cpp = custom_target('scroll C++ test view',
  input: 'tests/scroll.json', output: 'scroll_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
scroll_args = []
if lua_dep.found()
  scroll_args += custom_target('scroll Lua test view',
    input: 'tests/scroll.json', output: 'scroll_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
scroll_test = executable('designer-scroll-view-test',
  ['tests/scroll_view_test.cpp', scroll_cpp], dependencies: host_deps + [render_dep],
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated scroll areas', scroll_test, args: scroll_args)

composition_cpp = custom_target('composition C++ test view',
  input: 'tests/composition.json', output: 'composition_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
composition_args = []
if lua_dep.found()
  composition_args += custom_target('composition Lua test view',
    input: 'tests/composition.json', output: 'composition_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
composition_test = executable('designer-composition-view-test',
  ['tests/composition_view_test.cpp', composition_cpp], dependencies: host_deps + [render_dep],
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated layout composition', composition_test, args: composition_args)

shell_layout_cpp = custom_target('shell layout C++ test view',
  input: 'tests/shell_layout.json', output: 'shell_layout_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
shell_layout_args = []
if lua_dep.found()
  shell_layout_args += custom_target('shell layout Lua test view',
    input: 'tests/shell_layout.json', output: 'shell_layout_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
shell_layout_test = executable('designer-shell-layout-test',
  ['tests/shell_layout_test.cpp', shell_layout_cpp], dependencies: host_deps,
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated toolbar and split pane', shell_layout_test, args: shell_layout_args)

tabs_cpp = custom_target('tabs C++ test view',
  input: 'tests/tabs.json', output: 'tabs_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
tabs_args = []
if lua_dep.found()
  tabs_args += custom_target('tabs Lua test view',
    input: 'tests/tabs.json', output: 'tabs_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
tabs_test = executable('designer-tabs-view-test',
  ['tests/tabs_view_test.cpp', tabs_cpp], dependencies: host_deps,
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated tabs and page state', tabs_test, args: tabs_args)

switcher_cpp = custom_target('view switcher C++ test view',
  input: 'tests/switcher.json', output: 'switcher_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
switcher_args = []
if lua_dep.found()
  switcher_args += custom_target('view switcher Lua test view',
    input: 'tests/switcher.json', output: 'switcher_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
switcher_test = executable('designer-switcher-view-test',
  ['tests/switcher_view_test.cpp', switcher_cpp], dependencies: host_deps,
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated view switcher and motion policy', switcher_test, args: switcher_args)

disclosure_cpp = custom_target('disclosure C++ test view',
  input: 'tests/disclosure.json', output: 'disclosure_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
disclosure_args = []
if lua_dep.found()
  disclosure_args += custom_target('disclosure Lua test view',
    input: 'tests/disclosure.json', output: 'disclosure_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
disclosure_test = executable('designer-disclosure-view-test',
  ['tests/disclosure_view_test.cpp', disclosure_cpp], dependencies: host_deps,
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated disclosure and header action', disclosure_test, args: disclosure_args)

selection_cpp = custom_target('selection controls C++ test view',
  input: 'tests/selection.json', output: 'selection_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
selection_args = []
if lua_dep.found()
  selection_args += custom_target('selection controls Lua test view',
    input: 'tests/selection.json', output: 'selection_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
selection_test = executable('designer-selection-view-test',
  ['tests/selection_view_test.cpp', selection_cpp], dependencies: host_deps + [render_dep],
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated selection controls and bindings', selection_test, args: selection_args)

fields_cpp = custom_target('search and password C++ test view',
  input: 'tests/field_variants.json', output: 'field_variants_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
fields_args = []
if lua_dep.found()
  fields_args += custom_target('search and password Lua test view',
    input: 'tests/field_variants.json', output: 'field_variants_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
fields_test = executable('designer-field-variants-test',
  ['tests/field_variants_test.cpp', fields_cpp], dependencies: host_deps + [render_dep],
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated search and password fields', fields_test, args: fields_args)

code_cpp = custom_target('code block C++ test view',
  input: 'tests/code_block.json', output: 'code_block_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
code_args = []
if lua_dep.found()
  code_args += custom_target('code block Lua test view',
    input: 'tests/code_block.json', output: 'code_block_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
code_test = executable('designer-code-block-view-test',
  ['tests/code_block_view_test.cpp', code_cpp], dependencies: host_deps + [render_dep],
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated code block', code_test, args: code_args)

progress_cpp = custom_target('progress C++ test view',
  input: 'tests/progress.json', output: 'progress_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
progress_args = []
if lua_dep.found()
  progress_args += custom_target('progress Lua test view',
    input: 'tests/progress.json', output: 'progress_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
progress_test = executable('designer-progress-view-test',
  ['tests/progress_view_test.cpp', progress_cpp], dependencies: host_deps + [render_dep],
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated progress indicators', progress_test, args: progress_args)

attachments_cpp = custom_target('attached properties C++ test view',
  input: 'tests/attachments.json', output: 'attachments_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
attachments_args = []
if lua_dep.found()
  attachments_args += custom_target('attached properties Lua test view',
    input: 'tests/attachments.json', output: 'attachments_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
attachments_test = executable('designer-attachments-view-test',
  ['tests/attachments_view_test.cpp', attachments_cpp], dependencies: host_deps + [render_dep],
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated tooltips and badges', attachments_test, args: attachments_args)

icon_actions_cpp = custom_target('icon actions C++ test view',
  input: 'tests/icon_actions.json', output: 'icon_actions_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
icon_actions_args = []
if lua_dep.found()
  icon_actions_args += custom_target('icon actions Lua test view',
    input: 'tests/icon_actions.json', output: 'icon_actions_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
icon_actions_test = executable('designer-icon-actions-view-test',
  ['tests/icon_actions_view_test.cpp', icon_actions_cpp], dependencies: host_deps + [render_dep],
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated icon action buttons', icon_actions_test, args: icon_actions_args)

form_fields_cpp = custom_target('form fields C++ test view',
  input: 'tests/form_fields.json', output: 'form_fields_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
form_fields_args = []
if lua_dep.found()
  form_fields_args += custom_target('form fields Lua test view',
    input: 'tests/form_fields.json', output: 'form_fields_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
form_fields_test = executable('designer-form-fields-view-test',
  ['tests/form_fields_view_test.cpp', form_fields_cpp], dependencies: host_deps,
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated typed form fields', form_fields_test, args: form_fields_args)

paging_cpp = custom_target('paging C++ test view',
  input: 'tests/paging.json', output: 'paging_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
paging_args = []
if lua_dep.found()
  paging_args += custom_target('paging Lua test view',
    input: 'tests/paging.json', output: 'paging_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
paging_test = executable('designer-paging-view-test',
  ['tests/paging_view_test.cpp', paging_cpp], dependencies: host_deps,
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated pagination and carousel', paging_test, args: paging_args)

chips_cpp = custom_target('chips C++ test view',
  input: 'tests/chips.json', output: 'chips_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
chips_args = []
if lua_dep.found()
  chips_args += custom_target('chips Lua test view',
    input: 'tests/chips.json', output: 'chips_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
  )
endif
chips_test = executable('designer-chips-view-test',
  ['tests/chips_view_test.cpp', chips_cpp], dependencies: host_deps + [render_dep],
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated chip family', chips_test, args: chips_args)

date_time_cpp = custom_target('date and time C++ test view',
  input: 'tests/date_time.json', output: 'date_time_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
date_time_args = []
if lua_dep.found()
  date_time_args += custom_target('date and time Lua test view',
    input: 'tests/date_time.json', output: 'date_time_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
    build_by_default: true,
  )
endif
date_time_test = executable('designer-date-time-view-test',
  ['tests/date_time_view_test.cpp', date_time_cpp], dependencies: host_deps + [render_dep],
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated date and time pickers', date_time_test, args: date_time_args)

rich_text_cpp = custom_target('rich text C++ test view',
  input: 'tests/rich_text.json', output: 'rich_text_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
rich_text_args = []
if lua_dep.found()
  rich_text_args += custom_target('rich text Lua test view',
    input: 'tests/rich_text.json', output: 'rich_text_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
    build_by_default: true,
  )
endif
rich_text_test = executable('designer-rich-text-view-test',
  ['tests/rich_text_view_test.cpp', rich_text_cpp], dependencies: host_deps + [render_dep],
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated links and rich text', rich_text_test, args: rich_text_args)

media_cpp = custom_target('media C++ test view',
  input: 'tests/media.json', output: 'media_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
media_args = []
if lua_dep.found()
  media_args += custom_target('media Lua test view',
    input: 'tests/media.json', output: 'media_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
    build_by_default: true,
  )
endif
media_test = executable('designer-media-view-test',
  ['tests/media_view_test.cpp', media_cpp], dependencies: host_deps + [render_dep],
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated images and icons', media_test, args: media_args)

list_cpp = custom_target('list C++ test view',
  input: 'tests/list.json', output: 'list_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
list_args = []
if lua_dep.found()
  list_args += custom_target('list Lua test view',
    input: 'tests/list.json', output: 'list_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
    build_by_default: true,
  )
endif
list_test = executable('designer-list-view-test',
  ['tests/list_view_test.cpp', list_cpp], dependencies: host_deps,
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated list layout and item controls', list_test, args: list_args)

table_cpp = custom_target('table C++ test view',
  input: 'tests/table.json', output: 'table_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
table_args = []
if lua_dep.found()
  table_args += custom_target('table Lua test view',
    input: 'tests/table.json', output: 'table_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
    build_by_default: true,
  )
endif
table_test = executable('designer-table-view-test',
  ['tests/table_view_test.cpp', table_cpp], dependencies: host_deps,
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated typed table collections', table_test, args: table_args)

repeat_cpp = custom_target('repeat C++ test view',
  input: 'tests/repeat.json', output: 'repeat_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
repeat_args = []
if lua_dep.found()
  repeat_args += custom_target('repeat Lua test view',
    input: 'tests/repeat.json', output: 'repeat_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
    build_by_default: true,
  )
endif
repeat_test = executable('designer-repeat-view-test',
  ['tests/repeat_view_test.cpp', repeat_cpp], dependencies: host_deps,
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated keyed repeat templates', repeat_test, args: repeat_args)

drawer_cpp = custom_target('navigation drawer C++ test view',
  input: 'tests/navigation_drawer.json', output: 'navigation_drawer.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
drawer_args = []
if lua_dep.found()
  drawer_args += custom_target('navigation drawer Lua test view',
    input: 'tests/navigation_drawer.json', output: 'navigation_drawer.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
    build_by_default: true,
  )
endif
drawer_test = executable('designer-navigation-drawer-test',
  ['tests/navigation_drawer_test.cpp', drawer_cpp], dependencies: host_deps,
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated navigation drawer and rail', drawer_test, args: drawer_args)

chrome_cpp = custom_target('app bar and menus C++ test view',
  input: 'tests/chrome.json', output: 'chrome_view.hpp',
  command: [designer, '--export-cpp', '@INPUT@', '@OUTPUT@'],
)
chrome_args = []
if lua_dep.found()
  chrome_args += custom_target('app bar and menus Lua test view',
    input: 'tests/chrome.json', output: 'chrome_view.ui.lua',
    command: [designer, '--export-lua', '@INPUT@', '@OUTPUT@'],
    build_by_default: true,
  )
endif
chrome_test = executable('designer-chrome-view-test',
  ['tests/chrome_view_test.cpp', chrome_cpp], dependencies: host_deps,
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated app bar and action menus', chrome_test, args: chrome_args)

application_fixture = files('tests/application.json')
application_cpp = custom_target('application C++ fixture',
  input: application_fixture, output: 'application_fixture.hpp',
  command: [designer, '--export-application-file', '@INPUT@', 'application.hpp', '@OUTPUT@'],
)
application_args = application_fixture
application_runtime = []
application_deps = host_deps + [design_dep, i18n_dep]
if lua_dep.found()
  application_deps += dependency('plainroot-config')
  application_manifest = custom_target('application Lua manifest fixture',
    input: application_fixture, output: 'application.lua',
    command: [designer, '--export-application-file', '@INPUT@', 'application.lua', '@OUTPUT@'],
  )
  application_runtime += custom_target('application Lua host fixture',
    input: application_fixture, output: 'host.lua',
    command: [designer, '--export-application-file', '@INPUT@', 'host.lua', '@OUTPUT@'],
  )
  application_args += application_manifest
  foreach route : ['workspace', 'settings', 'details', 'keep_changes']
    name = 'view_' + route + '.ui.lua'
    runtime_view = custom_target('application ' + route + ' Lua fixture',
      input: application_fixture, output: name,
      command: [designer, '--export-application-file', '@INPUT@', name, '@OUTPUT@'],
    )
    application_runtime += runtime_view
    if route == 'workspace'
      workspace_lua = runtime_view
    endif
  endforeach
endif
application_test = executable('designer-application-test',
  ['tests/application_host_test.cpp', 'tests/application_window_fixture.cpp', application_cpp],
  dependencies: application_deps,
  cpp_args: host_flags, include_directories: designer_include,
)
test('designer generated application composition', application_test, args: application_args,
  depends: application_runtime)

if markdown_dep.found()
  slot_test = executable('designer-slot-lifecycle-test',
    ['tests/slot_lifecycle_test.cpp', application_cpp],
    dependencies: host_deps + [markdown_dep, render_dep],
    cpp_args: host_flags, include_directories: designer_include,
  )
  slot_args = []
  if lua_dep.found()
    slot_args += workspace_lua
  endif
  test('designer native document slot lifecycle', slot_test, args: slot_args)
endif

subdir('tests/fixture-po')
foreach locale : [['en', 'en_US'], ['de', 'de_DE'], ['ru', 'ru_RU'], ['ar', 'ar_EG'], ['he', 'he_IL']]
  test('designer application locale ' + locale[0], application_test, args: application_args,
    depends: application_runtime + fixture_catalogs,
    env: [
      'LC_ALL=' + locale[1] + '.UTF-8',
      'LANGUAGE=',
      'PLAINROOT_DESIGNER_FIXTURE_LANGUAGE=' + locale[0],
      'PLAINROOT_I18N_LOCALE_DIR=' + meson.current_build_dir() / 'tests/fixture-po',
    ],
  )
endforeach
