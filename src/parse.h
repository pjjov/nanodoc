/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

/** Module: Declaration parsing

    Deliberately NOT a C parser. It relies on the input assumptions listed
    in TODO.md (function pointers are always typedef'd, no complex array
    types, no tagged types defined inside parameter lists) and warns when a
    declaration doesn't fit instead of guessing.

    Strategy: normalize whitespace, remove `Strip-declaration` macros, then
    classify by the first tokens:

        #define NAME(...)   -> ND_DECL_MACRO_FUNC (ND_DECL_MACRO without parens)
        typedef ...         -> ND_DECL_TYPEDEF (function pointer typedefs get params)
        struct|union|enum   -> tag declaration, members split at depth 1
        ... NAME(...)       -> ND_DECL_FUNCTION (last identifier before the
                               first top-level `(` is the name)
        otherwise           -> ND_DECL_VARIABLE

    Function bodies (`{...}` after the parameter list) are discarded.
*/
#ifndef NANODOC_PARSE_H
#define NANODOC_PARSE_H

#include "common.h"

/** Splits `block` into declarations and parses each one, appending to `out`.
    Splitting rule: a declaration ends at a `;` at depth 0, or, for
    preprocessor lines, at the first newline not preceded by a backslash.
    Without `settings->decl_variants`, only the first declaration is parsed
    and a warning is emitted if there are more. With `macro_generics`,
    `#define vec(T)` style macros are accepted and `target` is set to `T`.
    Returns the number of declarations or a negative `nd_status`.
*/
int nd_parse_block(
    nd_ctx *ctx,
    nd_loc loc,
    const pstring_t *block,
    const nd_settings *settings,
    vec(nd_decl) out
);

/** Parses one declaration (no trailing `;`). Comments are removed; the doc
    comments of struct, union and enum members are kept in `nd_member.doc`.
    Attributes are displayed, but otherwise ignored.
*/
int nd_parse_decl(
    nd_ctx *ctx,
    nd_loc loc,
    const pstring_t *text,
    const nd_settings *settings,
    nd_decl *out
);

/** Parses a comma separated parameter list (outer parens removed), handling
    `void`, `...` and `char *argv[]`.
*/
int nd_parse_params(nd_ctx *ctx, const pstring_t *list, vec(nd_param) out);

/** Splits `{ a; b; }` / `{ A = 1, B }` members. */
int nd_parse_members(
    nd_ctx *ctx, const pstring_t *body, bool is_enum, vec(nd_member) out
);

/** Cuts the next declaration or preprocessor directive off `*cursor`, leaving
    the cursor after it. Returns false at the end of the text.
*/
bool nd_parse_next(const char **cursor, const char *end, pstring_t *out);

/** Skips whitespace, comments and stray semicolons. */
const char *nd_parse_skip_blank(const char *p, const char *end);

/** Whether a statement from `nd_parse_next` is a `#define`. */
bool nd_parse_is_define(const pstring_t *statement);

/** Removes every identifier in `settings->strip` from `text` (whole words
    only), optionally with a following `(...)` argument list, e.g.
    `ATTR(unused)`. Result is a new arena string.
*/
int nd_parse_strip(
    nd_ctx *ctx,
    const pstring_t *text,
    const nd_settings *settings,
    pstring_t *out
);

#endif /* NANODOC_PARSE_H */
