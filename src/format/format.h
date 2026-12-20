/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

/** Module: Output formats

    A format is a single function that turns an `nd_document` into files.
    Formats build their output in `pstring_t` buffers (`pstrfmt`, `%!html`
    for escaping) and write them with `nd_format_write`; they never touch
    stdio directly, which keeps them testable.

    Single vs. multiple files is a property of `nd_options.split`, handled
    inside each format:

        format    split=false       split=true
        json      one file          (ignored)
        md        one file          one file per module + index.md
        html      one page          one page per module + index.html
        man       one page          one page per entry (foo.3)
*/
#ifndef NANODOC_FORMAT_H
#define NANODOC_FORMAT_H

#include "args.h"
#include "common.h"

int nd_format_json(nd_ctx *ctx, nd_document *doc, const nd_options *opts);
int nd_format_markdown(nd_ctx *ctx, nd_document *doc, const nd_options *opts);
int nd_format_html(nd_ctx *ctx, nd_document *doc, const nd_options *opts);
int nd_format_roff(nd_ctx *ctx, nd_document *doc, const nd_options *opts);

/** Writes `doc` in the format selected by `opts`. */
int nd_format_document(nd_ctx *ctx, nd_document *doc, const nd_options *opts);

/* Helpers shared by the formats. */

/** Writes `data` to `path` (`NULL` or "-" is stdout). When `dir` is given,
    `path` is relative to it and the directory is created if needed.
*/
int nd_format_write(
    nd_ctx *ctx, const char *dir, const char *path, const pstring_t *data
);

/** Appends the contents of `opts->header_file` / `footer_file` (if set). */
int nd_format_header(nd_ctx *ctx, const nd_options *opts, pstring_t *out);
int nd_format_footer(nd_ctx *ctx, const nd_options *opts, pstring_t *out);

/** Document title: `--title`, else the only module's name, else "API reference". */
pstring_t nd_format_title(nd_document *doc, const nd_options *opts);

/** "function", "macro", "macro-function", ..., or "unknown". */
const char *nd_kind_name(enum nd_decl_kind kind);

/** Whether any parameter or member has a description. */
bool nd_format_any_described(vec(nd_param_doc) items);

/** Titled text shown after an entry's content; `text` may be empty. */
typedef struct nd_section {
    const char *title;
    const char *man_title; /* as a section of a manual page */
    const pstring_t *text;
} nd_section;

#define ND_SECTION_COUNT 5
void nd_format_sections(const nd_entry *e, nd_section out[ND_SECTION_COUNT]);

/** What is needed to link to entries from the page being written. */
typedef struct nd_links {
    nd_document *doc;
    const char *extension; /* of the other pages, "html" */
    bool split;            /* every module has its own page */
    const nd_module *module;
    const nd_entry *entry; /* never links to itself */
} nd_links;

/** Appends the anchor of an entry, unique within its page. */
void nd_format_anchor(
    const nd_links *links,
    const nd_module *mod,
    const nd_entry *e,
    pstring_t *out
);

/** If the code span `code` names an entry (`foo` or `foo()`), appends the link
    to it and returns true.
*/
bool nd_format_href(
    const nd_links *links, const pstring_t *code, pstring_t *out
);

/** Entries of `mod` grouped for display: ungrouped first, then each group in
    order. Calls `fn` once per group (name is empty for the ungrouped one).
*/
typedef int(nd_group_fn)(
    const pstring_t *group,
    nd_module *mod,
    const size_t *entries,
    size_t count,
    void *user
);
int nd_format_each_group(
    nd_ctx *ctx, nd_module *mod, nd_group_fn *fn, void *user
);

/** Short one-line form of `text` for lists: whitespace collapsed and cut after
    the first sentence. */
int nd_format_oneline(nd_ctx *ctx, const pstring_t *text, pstring_t *out);

/** Adds `by` levels to the ATX headings of `markdown` (outside code fences,
    capped at 6), so comment headings nest under the entry heading. */
int nd_format_shift_headings(
    nd_ctx *ctx, const pstring_t *markdown, int by, pstring_t *out
);

#endif /* NANODOC_FORMAT_H */
