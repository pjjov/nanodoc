# nanodoc -- minimalistic documentation generator
#
# Copyright (C) 2026 Предраг Јовановић
# SPDX-FileCopyrightText: 2026 Предраг Јовановић
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Look at the COPYING file for more information.

project('nanodoc', 'c', version: '1.1')

allocator_t_dep = dependency('allocator_t', version: '>=1.3.0', required: true)
cpolyfill_dep = dependency('cpolyfill', version: '>=2.2.0', required: true)
libiter_dep = dependency('libiter', version: '>=3.1.0', required: true, include_type: 'system')
pstring_dep = dependency('pstring', version: '>=2.0.1', required: true)
md4c_dep = dependency('md4c', required: true)
pcre2_dep = dependency('libpcre2-8', required: true)

sources = files(
  'src/main.c',
  'src/common.c',
  'src/scan.c',
  'src/args.c',
  'src/extract.c',
  'src/parse.c',
  'src/check.c',
  'src/transform.c',
  'src/format/format.c',
  'src/format/md.c',
  'src/format/json.c',
  'src/format/markdown.c',
  'src/format/html.c',
  'src/format/roff.c',
)

exe = executable(
  'nanodoc',
  sources: sources,
  include_directories: include_directories('src'),
  c_args: ['-DND_VERSION="@0@"'.format(meson.project_version())],
  dependencies: [
    allocator_t_dep,
    cpolyfill_dep,
    libiter_dep,
    pstring_dep,
    md4c_dep,
    pcre2_dep,
  ],
  install: true
)

golden = find_program('test/golden.sh')
foreach name : ['sample', 'features']
  foreach fmt : [['json', 'json'], ['md', 'md'], ['html', 'html'], ['man', '3']]
    test(
      'golden-@0@-@1@'.format(name, fmt[0]),
      golden,
      args: [exe, fmt[0], fmt[1], name],
      workdir: meson.project_source_root(),
    )
  endforeach
endforeach

test('regress', find_program('test/regress.sh'), args: [exe])
