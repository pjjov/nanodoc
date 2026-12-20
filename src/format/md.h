/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

/** Module: Markdown events (md4c)

    HTML and ROFF need to render the Markdown found in comments. md4c does the
    CommonMark parsing; this module adapts its callbacks into a smaller event
    interface so output formats never look at md4c types:

    - blocks: paragraphs, headings, fenced and indented code, bullet and
      numbered lists, block quotes, thematic breaks, tables
    - inlines: `code`, *emphasis*, **strong**, [links](url), images
    - raw HTML reaches `raw_html`; entities are decoded before `text`,
      also in URLs, which stay valid as long as `ctx`

    Renderers implement all of `nd_md_vt`; events arrive in document order. Tight
    list items deliver their text directly, without paragraph events.
*/
#ifndef NANODOC_MD_H
#define NANODOC_MD_H

#include "common.h"

enum nd_md_block {
    ND_MD_PARAGRAPH,
    ND_MD_HEADING, /* level in arg */
    ND_MD_CODE,    /* info string in text on enter, lines as text */
    ND_MD_LIST,    /* arg: start number, or ND_MD_BULLET */
    ND_MD_ITEM,
    ND_MD_QUOTE,
    ND_MD_RULE,
    ND_MD_TABLE,
    ND_MD_ROW,
    ND_MD_CELL, /* arg: nd_md_align, or-ed with ND_MD_HEADER */
};

#define ND_MD_BULLET (-1)
#define ND_MD_HEADER 4

enum nd_md_align {
    ND_MD_DEFAULT,
    ND_MD_LEFT,
    ND_MD_CENTER,
    ND_MD_RIGHT,
};

enum nd_md_span {
    ND_MD_CODESPAN,
    ND_MD_EM,
    ND_MD_STRONG,
    ND_MD_LINK,  /* destination in text on enter */
    ND_MD_IMAGE, /* source in text on enter, alt text as text */
};

typedef struct nd_md_vt {
    void (*enter_block)(
        void *user, enum nd_md_block type, int arg, const pstring_t *text
    );
    void (*leave_block)(void *user, enum nd_md_block type);
    void (*enter_span)(void *user, enum nd_md_span type, const pstring_t *text);
    void (*leave_span)(void *user, enum nd_md_span type);
    void (*text)(void *user, const pstring_t *text);
    void (*linebreak)(void *user);
    void (*softbreak)(void *user);
    void (*raw_html)(void *user, const pstring_t *html);
} nd_md_vt;

/** Walks `markdown`, calling `vt`. `heading_offset` is added to heading
    levels so a comment's `#` can nest under the entry's own heading.
*/
int nd_md_walk(
    nd_ctx *ctx,
    const pstring_t *markdown,
    int heading_offset,
    const nd_md_vt *vt,
    void *user
);

#endif /* NANODOC_MD_H */
