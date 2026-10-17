<!--
    nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
-->
# nanodoc

A minimalistic documentation generator for C headers. It extracts `/** ... */`
comments (Markdown with NaturalDocs-style keywords) together with the
declarations that follow them, and writes JSON, Markdown, HTML or man pages.

nanodoc does not parse all of C. It relies on well-formed headers and emits
warnings for anything it cannot understand.

## Building

Requires Meson, a GNU C compiler, and the system packages `md4c` and
`libpcre2-8` (found with pkg-config). The other dependencies (pstring,
cpolyfill, libiter, allocator_t) are fetched through the wraps in `subprojects/`.

```sh
meson setup build
meson compile -C build
meson test -C build
```

## Usage

```sh
nanodoc [options] header.h...
```

| Option | Description |
|--------|-------------|
| `-f, --format=FMT` | `json`, `md`, `html` or `man` (default `md`) |
| `-o, --output=PATH` | Output file, or directory with `--split` (default stdout) |
| `-s, --split` | One file per module (md, html) or per entry (man) |
| `-t, --title=TEXT` | Document title |
| `--header=FILE`, `--footer=FILE` | Text inserted before / after the content |
| `-k, --keywords=FILE` | Keyword lines applied before every input |
| `--strict` | Exit with an error if any warning was emitted |
| `--css=FILE`, `--[no-]toc` | HTML: extra CSS, table of contents |
| `--synopsis` | Man: generate a SYNOPSIS section |
| `--man-section`, `--man-source`, `--man-manual`, `--man-date` | Man page header fields |

Examples:

```sh
nanodoc -f html -o docs/api.html include/foo.h
nanodoc -f md -s -o docs/ include/*.h
nanodoc -f man --synopsis -o foo.3 include/foo.h
nanodoc -f json include/foo.h > api.json
```

## Writing documentation

```c
/** Module: Foo library
    Overview of the header, in **Markdown**.
*/

/** Group: Arithmetic */

/** Adds two numbers.

    Parameter: a first operand
    Parameter: b second operand
    Returns: the sum
*/
FOO_API int foo_add(int a, int b);
```

A documentation comment applies to the declaration block after it: everything
up to the first blank line that is not inside braces or parentheses.

### Keywords

A line `Keyword: value` inside a comment is a keyword if the name is known
(case-insensitive); anything else, such as `Note:` or `http://`, stays
Markdown. The value is trimmed and single-line, unless wrapped in double quotes
(C escapes are decoded), which allows several lines. Keywords can share a value
with a slash: `Returns/Errors: -1`.

| Keyword | Meaning |
|---------|---------|
| `Name` | Name to use instead of the extracted one |
| `Module` / `File` / `Title` | The comment describes the whole file |
| `Group` | Groups the declarations that follow; empty value ends the group |
| `Parameter` | `name description` for one parameter (optional) |
| `Returns`, `Errors`, `Throws` | Return value, error codes, exceptions |
| `Enable-macro-generics` | Allow generic types such as `vec(T)` in declarations |
| `Enable-declaration-variants` | One comment for several declarations; the first is the main one |
| `Custom-prototype` | `true`, `false`, `toggle` or `once`: the prototype is written at the top of the comment, followed by a blank line |
| `Strip-declaration` | Macro names removed from displayed declarations (`API NORETURN`) |

The `Enable-*`, `Custom-prototype` and `Strip-declaration` settings stay in
effect for the rest of the file. A comment containing only keywords does not
produce an entry. Put recurring settings in a file and pass it with `-k`:

```
Strip-declaration: FOO_API FOO_INLINE
Enable-declaration-variants: true
```

### Assumptions about the input

- function pointers are always `typedef`'d,
- no array types more complex than `char *argv[]`,
- `struct`, `union` and `enum` are never defined inside parameter lists.

## Project layout

```
src/args.c        command line options
src/extract.c     comments, keywords and declaration blocks
src/parse.c       C declaration parsing
src/transform.c   comments + declarations -> document model
src/format/       json, markdown, html, roff writers (md.c wraps md4c)
test/             sample header and golden outputs (test/golden.sh)
```

## Limitations

Member documentation (`/**< */`) is not parsed, preprocessor conditionals are
skipped rather than evaluated, and input files cannot be read from pipes.

## License

See [COPYING](./COPYING) file for more information.
