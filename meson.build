project('prgm', 'c',
  version: '1.0.0',
  license: 'Apache-2.0',
  default_options: [
    'c_std=c99',
    'warning_level=3',
    'b_ndebug=if-release'
  ]
)

ver_parts = meson.project_version().split('.')
ver_major = ver_parts[0]
ver_minor = ver_parts[1]
ver_patch = ver_parts[2]

ver_conf = configuration_data()
ver_conf.set('PRGM_VERSION_MAJOR', ver_major)
ver_conf.set('PRGM_VERSION_MINOR', ver_minor)
ver_conf.set('PRGM_VERSION_PATCH', ver_patch)
ver_conf.set('VERSION', meson.project_version())

prgm_h = configure_file(
  input: 'include/prgm.h.in',
  output: 'prgm.h',
  configuration: ver_conf
)

prgm_man1 = configure_file(
  input: 'prgm.1.in',
  output: 'prgm.1',
  configuration: ver_conf
)

libprgm_man3 = configure_file(
  input: 'libprgm.3.in',
  output: 'libprgm.3',
  configuration: ver_conf
)

cc = meson.get_compiler('c')
dl_dep = cc.find_library('dl', required: false)

inc = include_directories('include')
build_inc = include_directories('.')

libprgm_sources = files(
  'src/util.c',
  'src/instance.c',
  'src/project.c',
  'src/ext.c',
)

libprgm = library('prgm',
  libprgm_sources,
  include_directories: [build_inc, inc],
  c_args: ['-DPRGM_BUILDING'],
  gnu_symbol_visibility: 'hidden',
  version: meson.project_version(),
  soversion: ver_major,
  dependencies: [dl_dep],
  install: true
)

install_headers(prgm_h, 'include/meta.h')
install_man(prgm_man1, libprgm_man3)

import('pkgconfig').generate(libprgm,
  description: 'Plain project workspace manager library',
  version: meson.project_version()
)

prgm_dep = declare_dependency(
  link_with: libprgm,
  include_directories: [build_inc, inc]
)

sys_plugin_dir = get_option('prefix') / get_option('libdir') / 'prgm' / 'plugins'
local_libdir = get_option('libdir').endswith('lib64') ? 'lib64' : 'lib'
local_plugin_dir = '/usr/local' / local_libdir / 'prgm' / 'plugins'

prgm_c_args = ['-DPRGM_SYSTEM_PLUGIN_DIR="@0@"'.format(sys_plugin_dir)]
if local_plugin_dir != sys_plugin_dir
  prgm_c_args += ['-DPRGM_LOCAL_PLUGIN_DIR="@0@"'.format(local_plugin_dir)]
endif

prgm_bin = executable('prgm',
  'src/main.c',
  c_args: prgm_c_args,
  dependencies: [prgm_dep],
  install: true
)

mod_sample = shared_module('mod_sample',
  'tests/mod_sample.c',
  dependencies: [prgm_dep],
  name_prefix: ''
)

mod_bad_abi = shared_module('mod_bad_abi',
  'tests/mod_bad_abi.c',
  dependencies: [prgm_dep],
  name_prefix: ''
)

test_args = [mod_sample, mod_bad_abi, prgm_bin]

test_prgm = executable('test_prgm',
  'tests/test_prgm.c',
  c_args: [
    '-DPRGM_INCLUDE_DIR="@0@"'.format(meson.project_source_root() / 'include'),
    '-DPRGM_BUILD_INCLUDE_DIR="@0@"'.format(meson.current_build_dir()),
  ],
  dependencies: [prgm_dep]
)

test('unit_tests', test_prgm, args: test_args)

