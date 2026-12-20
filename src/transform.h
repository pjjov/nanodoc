/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

/** Module: Comment -> document transformation

    Turns the extractor's comments plus parsed declarations into the
    `nd_document` consumed by formats. All semantic decisions live here, so
    formats stay dumb printers:

    - Module/File/Title comment -> `nd_module.name/content`.
    - Group keyword -> current group for the following entries (until the
      next Group; `Group:` with an empty value ends grouping).
    - Name keyword -> `nd_entry.name`, otherwise the first declaration's name.
    - Parameter keywords are matched to parsed parameters by name; unknown
      names warn. Parameters of undocumented comments still appear.
    - Returns/Errors/Throws copy through; Returns on a `void` function warns.
    - Variants: with Enable-declaration-variants all declarations become
      `nd_entry.decls` (first is main).
    - Custom prototype replaces the generated `prototype` text.
    - `id` is a slug of the name, de-duplicated within the module by
      appending `-2`, `-3`, ...
    - `summary` is the first paragraph of the content.
*/
#ifndef NANODOC_TRANSFORM_H
#define NANODOC_TRANSFORM_H

#include "common.h"

/** Initializes an empty document. */
int nd_document_init(nd_ctx *ctx, nd_document *doc);

/** Fills the symbol table once every file was added; `doc->modules` and their
    entries must not change after this.
*/
int nd_document_index(nd_ctx *ctx, nd_document *doc);

/** Finds the entry called `name`, preferring the one inside of `scope`. The
    names of declaration variants work too. Returns `NULL` if there is none.
*/
const nd_symbol *nd_document_find(
    nd_document *doc, const nd_module *scope, const pstring_t *name
);

/** Appends a module for one file (extract + parse + transform of its
    comments) to `doc`. Warnings never fail this function; I/O errors do.
*/
int nd_transform_file(nd_ctx *ctx, const char *path, nd_document *doc);

/** Lower level: builds a module from already extracted comments. */
int nd_transform_comments(
    nd_ctx *ctx, const char *path, vec(nd_comment) comments, nd_module *out
);

/** Creates a slug usable as anchor and file name. */
int nd_slugify(nd_ctx *ctx, const pstring_t *name, pstring_t *out);

/** Returns the first Markdown paragraph of `content` as a slice. */
pstring_t nd_summary(const pstring_t *content);

#endif /* NANODOC_TRANSFORM_H */
