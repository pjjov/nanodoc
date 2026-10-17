/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "md.h"

#include <md4c.h>
#include <stdio.h>
#include <stdlib.h>

struct walk {
    const nd_md_vt *vt;
    void *user;
    int offset;
};

static int enter_block(MD_BLOCKTYPE type, void *detail, void *userdata) {
    struct walk *w = userdata;
    const nd_md_vt *vt = w->vt;
    pstring_t text = { 0 };

    if (!vt->enter_block)
        return 0;
    switch (type) {
    case MD_BLOCK_P:
        vt->enter_block(w->user, ND_MD_PARAGRAPH, 0, NULL);
        break;
    case MD_BLOCK_H: {
        int level = (int)((MD_BLOCK_H_DETAIL *)detail)->level + w->offset;
        vt->enter_block(w->user, ND_MD_HEADING, level > 6 ? 6 : level, NULL);
        break;
    }
    case MD_BLOCK_CODE: {
        MD_BLOCK_CODE_DETAIL *d = detail;
        text = nd_slice(d->lang.text, d->lang.size);
        vt->enter_block(w->user, ND_MD_CODE, 0, &text);
        break;
    }
    case MD_BLOCK_UL:
        vt->enter_block(w->user, ND_MD_LIST, 0, NULL);
        break;
    case MD_BLOCK_OL:
        vt->enter_block(
            w->user,
            ND_MD_LIST,
            (int)((MD_BLOCK_OL_DETAIL *)detail)->start,
            NULL
        );
        break;
    case MD_BLOCK_LI:
        vt->enter_block(w->user, ND_MD_ITEM, 0, NULL);
        break;
    case MD_BLOCK_QUOTE:
        vt->enter_block(w->user, ND_MD_QUOTE, 0, NULL);
        break;
    case MD_BLOCK_HR:
        vt->enter_block(w->user, ND_MD_RULE, 0, NULL);
        break;
    default:
        break; /* DOC, HTML (raw text arrives as MD_TEXT_HTML), tables */
    }
    return 0;
}

static int leave_block(MD_BLOCKTYPE type, void *detail, void *userdata) {
    struct walk *w = userdata;
    const nd_md_vt *vt = w->vt;
    (void)detail;

    if (!vt->leave_block)
        return 0;
    switch (type) {
    case MD_BLOCK_P:
        vt->leave_block(w->user, ND_MD_PARAGRAPH);
        break;
    case MD_BLOCK_H:
        vt->leave_block(w->user, ND_MD_HEADING);
        break;
    case MD_BLOCK_CODE:
        vt->leave_block(w->user, ND_MD_CODE);
        break;
    case MD_BLOCK_UL:
    case MD_BLOCK_OL:
        vt->leave_block(w->user, ND_MD_LIST);
        break;
    case MD_BLOCK_LI:
        vt->leave_block(w->user, ND_MD_ITEM);
        break;
    case MD_BLOCK_QUOTE:
        vt->leave_block(w->user, ND_MD_QUOTE);
        break;
    case MD_BLOCK_HR:
        vt->leave_block(w->user, ND_MD_RULE);
        break;
    default:
        break;
    }
    return 0;
}

static int enter_span(MD_SPANTYPE type, void *detail, void *userdata) {
    struct walk *w = userdata;
    const nd_md_vt *vt = w->vt;
    pstring_t text = { 0 };

    if (!vt->enter_span)
        return 0;
    switch (type) {
    case MD_SPAN_CODE:
        vt->enter_span(w->user, ND_MD_CODESPAN, NULL);
        break;
    case MD_SPAN_EM:
        vt->enter_span(w->user, ND_MD_EM, NULL);
        break;
    case MD_SPAN_STRONG:
        vt->enter_span(w->user, ND_MD_STRONG, NULL);
        break;
    case MD_SPAN_A: {
        MD_SPAN_A_DETAIL *d = detail;
        text = nd_slice(d->href.text, d->href.size);
        vt->enter_span(w->user, ND_MD_LINK, &text);
        break;
    }
    case MD_SPAN_IMG: {
        MD_SPAN_IMG_DETAIL *d = detail;
        text = nd_slice(d->src.text, d->src.size);
        vt->enter_span(w->user, ND_MD_IMAGE, &text);
        break;
    }
    default:
        break;
    }
    return 0;
}

static int leave_span(MD_SPANTYPE type, void *detail, void *userdata) {
    struct walk *w = userdata;
    const nd_md_vt *vt = w->vt;
    pstring_t text = { 0 };

    if (!vt->leave_span)
        return 0;
    switch (type) {
    case MD_SPAN_CODE:
        vt->leave_span(w->user, ND_MD_CODESPAN);
        break;
    case MD_SPAN_EM:
        vt->leave_span(w->user, ND_MD_EM);
        break;
    case MD_SPAN_STRONG:
        vt->leave_span(w->user, ND_MD_STRONG);
        break;
    case MD_SPAN_A: {
        MD_SPAN_A_DETAIL *d = detail;
        text = nd_slice(d->href.text, d->href.size);
        (void)text;
        vt->leave_span(w->user, ND_MD_LINK);
        break;
    }
    case MD_SPAN_IMG:
        vt->leave_span(w->user, ND_MD_IMAGE);
        break;
    default:
        break;
    }
    return 0;
}

/* Decodes `&name;` / `&#N;` / `&#xN;` into UTF-8, or returns 0. */
static size_t decode_entity(const char *s, size_t n, char out[8]) {
    static const struct {
        const char *name;
        const char *text;
    } named[] = {
        { "&amp;", "&" },
        { "&lt;", "<" },
        { "&gt;", ">" },
        { "&quot;", "\"" },
        { "&apos;", "'" },
        { "&nbsp;", "\xC2\xA0" },
        { "&copy;", "\xC2\xA9" },
        { "&mdash;", "\xE2\x80\x94" },
        { "&ndash;", "\xE2\x80\x93" },
        { "&hellip;", "\xE2\x80\xA6" },
    };
    for (size_t i = 0; i < sizeof(named) / sizeof(named[0]); i++) {
        if (strlen(named[i].name) == n && memcmp(named[i].name, s, n) == 0) {
            size_t len = strlen(named[i].text);
            memcpy(out, named[i].text, len);
            return len;
        }
    }
    if (n > 3 && s[1] == '#') {
        char buf[16];
        if (n - 3 >= sizeof(buf))
            return 0;
        bool hex = s[2] == 'x' || s[2] == 'X';
        size_t skip = hex ? 3 : 2;
        memcpy(buf, s + skip, n - skip - 1);
        buf[n - skip - 1] = '\0';
        unsigned long cp = strtoul(buf, NULL, hex ? 16 : 10);
        if (cp == 0 || cp > 0x10FFFF)
            return 0;
        char *end = pstr_write_utf8(out, (uint32_t)cp);
        return (size_t)(end - out);
    }
    return 0;
}

static int on_text(
    MD_TEXTTYPE type, const MD_CHAR *text, MD_SIZE size, void *userdata
) {
    struct walk *w = userdata;
    const nd_md_vt *vt = w->vt;
    pstring_t s = nd_slice(text, size);

    switch (type) {
    case MD_TEXT_BR:
        if (vt->linebreak)
            vt->linebreak(w->user);
        break;
    case MD_TEXT_SOFTBR:
        if (vt->softbreak)
            vt->softbreak(w->user);
        break;
    case MD_TEXT_HTML:
        if (vt->raw_html)
            vt->raw_html(w->user, &s);
        break;
    case MD_TEXT_ENTITY: {
        char buf[8];
        size_t n = decode_entity(text, size, buf);
        if (n) {
            s = nd_slice(buf, n);
        }
        if (vt->text)
            vt->text(w->user, &s);
        break;
    }
    case MD_TEXT_NULLCHAR:
        s = nd_slice("\xEF\xBF\xBD", 3);
        /* fallthrough */
    default:
        if (vt->text)
            vt->text(w->user, &s);
        break;
    }
    return 0;
}

int nd_md_walk(
    nd_ctx *ctx,
    const pstring_t *markdown,
    int heading_offset,
    const nd_md_vt *vt,
    void *user
) {
    struct walk w = { vt, user, heading_offset };
    MD_PARSER parser = {
        0,           MD_FLAG_PERMISSIVEAUTOLINKS,
        enter_block, leave_block,
        enter_span,  leave_span,
        on_text,     NULL,
        NULL,
    };
    (void)ctx;
    if (md_parse(pstrbuf(markdown), (MD_SIZE)pstrlen(markdown), &parser, &w))
        return ND_EPARSE;
    return ND_OK;
}
