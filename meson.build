project('prgm', 'c',
  version: '0.1.0',
  default_options: [
    'c_std=c99',
    'warning_level=3',
    'b_ndebug=if-release'
  ]
)

cc = meson.get_compiler('c')
dl_dep = cc.find_library('dl', required: false)

inc = include_directories('include')

libprgm_sources = files(
  'src/util.c',
  'src/instance.c',
  'src/project.c',
  'src/ext.c',
)

libprgm = library('prgm',
  libprgm_sources,
  include_directories: inc,
  c_args: ['-DPRGM_BUILDING'],
  gnu_symbol_visibility: 'hidden',
  version: meson.project_version(),
  soversion: '1',
  dependencies: [dl_dep],
  install: true
)

install_headers('include/prgm.h', 'include/meta.h')
install_man('prgm.1', 'libprgm.3')

import('pkgconfig').generate(libprgm,
  description: 'Plain project workspace manager library',
  version: meson.project_version()
)

prgm_dep = declare_dependency(
  link_with: libprgm,
  include_directories: inc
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
  c_args: ['-DPRGM_INCLUDE_DIR="@0@"'.format(meson.project_source_root() / 'include')],
  dependencies: [prgm_dep]
)

test('unit_tests', test_prgm, args: test_args)

