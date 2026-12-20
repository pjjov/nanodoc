/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

/** Module: Comment and keyword extraction

    Scans source text for doc comments (opened with slash-star-star) and, for each, cuts out the
    declaration block that follows it. No C parsing happens here.

    Algorithm for one file:
    1. Find the next comment opener (slash, two stars; not three stars, and
       not the empty comment) with `pstrmatch`.
    2. Find the closing star-slash. Strip the leading ` * ` decoration of each line.
    3. Walk the lines of the body: a line matching
       `^[a-zA-Z0-9_/-]+:` whose slash-separated parts are all known
       keywords is a keyword line; its value is the rest of the line, or
       a quoted string (possibly spanning lines) decoded with
       `pstrdec_cstring`. Everything else is Markdown content.
    4. Update the sticky `nd_settings` from Enable-*, Custom-prototype and
       Strip-declaration keywords.
    5. From the end of the comment, scan forward to the first blank line
       that is at brace/paren depth 0. That slice is
       `decl_block`. Strings, char literals and comments inside the block
       are skipped while counting.
    6. If Custom-prototype applies, split the prototype off the top of the
       content using the same blank-line rule.
    7. Drop comments that carry only keywords and no content AND no
       declaration, unless they carry Module/File/Title or Group (these are
       kept: transform needs them).
*/
#ifndef NANODOC_EXTRACT_H
#define NANODOC_EXTRACT_H

#include "common.h"

/** Reads `path` into the arena and converts CRLF line endings. Errors: ND_EIO, ND_ENOMEM. */
int nd_extract_read(nd_ctx *ctx, const char *path, pstring_t *out);

/** Reads keyword lines from `path` (the `--keywords` file) and applies them
    to `settings`. The file uses the same syntax as a comment body.
*/
int nd_extract_load_keywords(
    nd_ctx *ctx, const char *path, nd_settings *settings
);

/** Extracts all documentation comments from `source`.
    `settings` is the initial sticky state (copy it per file) and is updated
    as keywords are met. Comments are appended to `out`.
    Malformed comments produce warnings and are skipped.
    `gaps` receives the slices of `source` that no comment documents.
*/
int nd_extract_comments(
    nd_ctx *ctx,
    const char *path,
    const pstring_t *source,
    nd_settings *settings,
    vec(nd_comment) out,
    vec(pstring_t) gaps
);

/* Lower level pieces, exposed for testing. */

/** Parses a keyword line starting at `*cursor`. On success advances the
    cursor past the value (including a multi-line quoted value) and appends
    one `nd_keyword` per slash-joined name.
    Returns `ND_OK`, or `ND_EPARSE` if the line isn't a keyword line (cursor
    unchanged).
*/
int nd_extract_keyword_line(
    nd_ctx *ctx, nd_loc loc, pstring_t *cursor, vec(nd_keyword) out
);

/** Cuts the declaration block off the start of `text`: everything up to the
    first blank (or whitespace-only) line that is
    outside braces/parens/brackets. Strings, char literals and comments are
    skipped while counting, backslash-newline continues a line, and a line
    starting a new doc comment ends the block early (so undocumented-neighbour
    blocks aren't swallowed).
    The rest of the line the comment closed on is skipped first.
    `block` receives the trimmed block (a slice of `text`). Returns the number
    of bytes consumed from `text`, including the separating blank line.
*/
size_t nd_extract_block(const pstring_t *text, pstring_t *block);

/** Initial (empty) settings. */
int nd_settings_init(nd_ctx *ctx, nd_settings *settings);

/** Looks up a keyword by its spelling, case-insensitively. */
enum nd_keyword_id nd_keyword_lookup(const pstring_t *name);
const char *nd_keyword_name(enum nd_keyword_id id);

#endif /* NANODOC_EXTRACT_H */
