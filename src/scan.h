/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

/** Module: Text scanning helpers

    Pieces shared by the extractor, the parser and the Markdown writers.
    Input always uses `\n` line endings, see `nd_extract_read`.
*/
#ifndef NANODOC_SCAN_H
#define NANODOC_SCAN_H

#include "common.h"

/** Returns the pointer after the string or character literal starting at `p`.
    An unterminated literal stops at the end of its line.
*/
const char *nd_skip_literal(const char *p, const char *end);

/** Returns the pointer after the literal or comment starting at `p`, or `p`
    itself if there is none.
*/
const char *nd_skip_opaque(const char *p, const char *end);

/** Returns the pointer to the `\n` ending the line at `p`, or `end`. */
const char *nd_line_end(const char *p, const char *end);

/** Copies `text` without trailing blanks, removing the indentation shared by
    every line after the first one.
*/
int nd_dedent(nd_ctx *ctx, const pstring_t *text, pstring_t *out);

/** Cleans the text between a comment's opener and closer: removes the leading
    ` * ` decoration and the common indentation.
*/
int nd_comment_text(nd_ctx *ctx, const pstring_t *body, pstring_t *out);

/** State of the fenced code block around the current Markdown line. */
typedef struct nd_fence {
    char mark; /* '`', '~', or 0 outside of a fence */
    size_t length;
} nd_fence;

/** Advances `fence` over one line (without its `\n`). Returns true if the line
    opens, closes or is inside of a fenced code block. As in CommonMark, only
    a fence of the same character that is at least as long closes a block.
*/
bool nd_fence_line(nd_fence *fence, const char *line, size_t len);

#endif /* NANODOC_SCAN_H */
