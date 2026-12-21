/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

/** Module: Command line arguments

    Parsed with `pf_argparse.h`. Every output-related setting lives in
    `nd_options`, which is read-only after `nd_args_parse`; stages and
    formats receive it through `nd_ctx.opts`.

    Usage:
        nanodoc [options] header.h...
*/
#ifndef NANODOC_ARGS_H
#define NANODOC_ARGS_H

#include "common.h"

enum nd_format_id {
    ND_FORMAT_JSON,
    ND_FORMAT_MARKDOWN,
    ND_FORMAT_HTML,
    ND_FORMAT_ROFF,
};

typedef struct nd_options {
    /** Input headers. Item order is output order. */
    vec(const char *) inputs;

    enum nd_format_id format; /* -f, --format json|md|html|man */
    /** -o, --output. File when `split` is false, directory otherwise.
        `NULL` or "-" means stdout (not allowed with `split`).
    */
    const char *output;
    /** --split: one file per module (md, html) or per entry (man). */
    bool split;

    /** -k, --keywords FILE: keyword lines applied before each input is read
        (e.g. `Strip-declaration: API NORETURN`). May be `NULL`.
    */
    const char *keywords_file;

    /* Shared by all formats. */
    const char *title;       /* --title */
    const char *header_file; /* --header: verbatim text before the content */
    const char *footer_file; /* --footer: verbatim text after the content */
    bool strict;       /* --strict: warnings make the exit code non-zero */
    bool undocumented; /* --undocumented: warn about items w/o comment */

    /* HTML */
    const char *css_file; /* --css: embedded in a <style> block */
    bool toc;             /* --toc / --no-toc */

    /* ROFF */
    bool synopsis;           /* --synopsis: generate a SYNOPSIS section */
    const char *include_dir; /* --include-dir: #include paths start here */
    const char *man_name;    /* --man-name: page name, unless `split` */
    const char *man_section; /* --man-section, default "3" */
    const char *man_source;  /* --man-source, e.g. "libfoo 1.2" */
    const char *man_manual;  /* --man-manual, e.g. "libfoo manual" */
    const char *man_date;    /* --man-date, omitted by default */
} nd_options;

/** Parses `argv` into `out` (strings point into `argv`, vectors are
    allocated from `ctx->alloc`). Handles --help/--version itself.
    Returns `ND_OK`, `ND_EINVAL` for a usage error (already reported), or
    a positive value if the program should exit successfully (help).
*/
int nd_args_parse(nd_ctx *ctx, int argc, char *argv[], nd_options *out);

#endif /* NANODOC_ARGS_H */
