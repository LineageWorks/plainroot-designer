project(
  'plainroot-designer',
  'cpp',
  version: '0.1.0',
  license: 'GPL-3.0-or-later',
  license_files: ['LICENSE'],
  meson_version: '>= 1.3.0',
  default_options: ['cpp_std=c++23', 'warning_level=3'],
)

toolkit_dep = dependency('plainroot-toolkit', method: 'pkg-config')
ui_dep = dependency('plainroot-ui', version: '>= 0.34.14', method: 'pkg-config')
core_dep = dependency('plainroot-core', method: 'pkg-config')
i18n_dep = dependency('plainroot-i18n', method: 'pkg-config')
json_dep = dependency('nlohmann_json', method: 'pkg-config')
icu_dep = dependency('icu-uc', method: 'pkg-config')
markdown_dep = dependency('plainroot-ui-mdviewer', method: 'pkg-config', required: false)

designer_include = include_directories('src')
design_library = static_library(
  'designer-document',
  ['src/design_document.cpp', 'src/view_export.cpp'],
  dependencies: json_dep,
)
design_dep = declare_dependency(link_with: design_library, include_directories: designer_include)

document_test = executable('designer-document-test', 'tests/document_test.cpp',
  dependencies: design_dep,
)
test('designer document and deterministic exports', document_test)

designer_deps = [design_dep, toolkit_dep, ui_dep, core_dep, i18n_dep, icu_dep]
designer_args = []
if markdown_dep.found()
  designer_deps += markdown_dep
  designer_args += '-DDESIGNER_WITH_MARKDOWN'
endif

designer_ui = static_library('designer-ui', [
  'src/design_files.cpp',
  'src/designer_drag.cpp',
  'src/designer_files.cpp',
  'src/designer_layout.cpp',
  'src/designer_menu.cpp',
  'src/designer_sheet.cpp',
  'src/designer_ui.cpp',
  'src/designer_viewport.cpp',
  'src/live_preview.cpp',
], dependencies: designer_deps, cpp_args: designer_args)
designer_ui_dep = declare_dependency(link_with: designer_ui, dependencies: designer_deps)
designer = executable('plainroot-designer', 'src/main.cpp',
  dependencies: designer_ui_dep, install: true,
  cpp_args: ['-DPLAINROOT_DESIGNER_VERSION="@0@"'.format(meson.project_version())],
)
install_data('data/org.plainroot.designer.desktop',
  install_dir: get_option('datadir') / 'applications',
)
workflow_test = executable('designer-workflow-test', 'tests/design_workflow_test.cpp',
  dependencies: designer_ui_dep,
)
test('designer author preview save and reopen', workflow_test)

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
lua_dep = dependency('plainroot-toolkit-lua', method: 'pkg-config', required: false)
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
