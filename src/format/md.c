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
    nd_ctx *ctx;
    const nd_md_vt *vt;
    void *user;
    int offset;
};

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

/* Copies an attribute, such as an URL, with its entities decoded. md4c may
   release the original before the block or span ends. */
static pstring_t attribute(struct walk *w, const MD_ATTRIBUTE *attr) {
    pstring_t out;
    if (attr->size == 0 || nd_buf(w->ctx, &out))
        return (pstring_t) { 0 };
    for (int i = 0; attr->substr_offsets[i] < attr->size; i++) {
        const char *s = attr->text + attr->substr_offsets[i];
        size_t n = attr->substr_offsets[i + 1] - attr->substr_offsets[i];
        char buf[8];
        size_t decoded = attr->substr_types[i] == MD_TEXT_ENTITY
            ? decode_entity(s, n, buf)
            : 0;
        nd_cat(&out, decoded ? buf : s, decoded ? decoded : n);
    }
    return out;
}

/* The event for a md4c block, or -1 for the ones without (the document itself,
   raw HTML, whose text arrives as MD_TEXT_HTML, and table sections). */
static int block_event(MD_BLOCKTYPE type) {
    switch (type) {
    case MD_BLOCK_P:
        return ND_MD_PARAGRAPH;
    case MD_BLOCK_H:
        return ND_MD_HEADING;
    case MD_BLOCK_CODE:
        return ND_MD_CODE;
    case MD_BLOCK_UL:
    case MD_BLOCK_OL:
        return ND_MD_LIST;
    case MD_BLOCK_LI:
        return ND_MD_ITEM;
    case MD_BLOCK_QUOTE:
        return ND_MD_QUOTE;
    case MD_BLOCK_HR:
        return ND_MD_RULE;
    case MD_BLOCK_TABLE:
        return ND_MD_TABLE;
    case MD_BLOCK_TR:
        return ND_MD_ROW;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD:
        return ND_MD_CELL;
    default:
        return -1;
    }
}

static int enter_block(MD_BLOCKTYPE type, void *detail, void *userdata) {
    struct walk *w = userdata;
    int event = block_event(type);
    int arg = 0;
    pstring_t text = { 0 };

    if (event < 0)
        return 0;
    switch (type) {
    case MD_BLOCK_H:
        arg = (int)((MD_BLOCK_H_DETAIL *)detail)->level + w->offset;
        arg = arg > 6 ? 6 : arg;
        break;
    case MD_BLOCK_CODE: {
        text = attribute(w, &((MD_BLOCK_CODE_DETAIL *)detail)->lang);
        break;
    }
    case MD_BLOCK_UL:
        arg = ND_MD_BULLET;
        break;
    case MD_BLOCK_OL:
        arg = (int)((MD_BLOCK_OL_DETAIL *)detail)->start;
        break;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD:
        arg = (int)((MD_BLOCK_TD_DETAIL *)detail)->align;
        arg |= type == MD_BLOCK_TH ? ND_MD_HEADER : 0;
        break;
    default:
        break;
    }
    w->vt->enter_block(w->user, (enum nd_md_block)event, arg, &text);
    return 0;
}

static int leave_block(MD_BLOCKTYPE type, void *detail, void *userdata) {
    struct walk *w = userdata;
    int event = block_event(type);
    (void)detail;
    if (event >= 0)
        w->vt->leave_block(w->user, (enum nd_md_block)event);
    return 0;
}

static int span_event(MD_SPANTYPE type) {
    switch (type) {
    case MD_SPAN_CODE:
        return ND_MD_CODESPAN;
    case MD_SPAN_EM:
        return ND_MD_EM;
    case MD_SPAN_STRONG:
        return ND_MD_STRONG;
    case MD_SPAN_A:
        return ND_MD_LINK;
    case MD_SPAN_IMG:
        return ND_MD_IMAGE;
    default:
        return -1;
    }
}

static int enter_span(MD_SPANTYPE type, void *detail, void *userdata) {
    struct walk *w = userdata;
    int event = span_event(type);
    pstring_t text = { 0 };

    if (event < 0)
        return 0;
    if (type == MD_SPAN_A) {
        text = attribute(w, &((MD_SPAN_A_DETAIL *)detail)->href);
    } else if (type == MD_SPAN_IMG) {
        text = attribute(w, &((MD_SPAN_IMG_DETAIL *)detail)->src);
    }
    w->vt->enter_span(w->user, (enum nd_md_span)event, &text);
    return 0;
}

static int leave_span(MD_SPANTYPE type, void *detail, void *userdata) {
    struct walk *w = userdata;
    int event = span_event(type);
    (void)detail;
    if (event >= 0)
        w->vt->leave_span(w->user, (enum nd_md_span)event);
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
        vt->linebreak(w->user);
        break;
    case MD_TEXT_SOFTBR:
        vt->softbreak(w->user);
        break;
    case MD_TEXT_HTML:
        vt->raw_html(w->user, &s);
        break;
    case MD_TEXT_ENTITY: {
        char buf[8];
        size_t n = decode_entity(text, size, buf);
        if (n)
            s = nd_slice(buf, n);
        vt->text(w->user, &s);
        break;
    }
    case MD_TEXT_NULLCHAR:
        s = nd_slice("\xEF\xBF\xBD", 3);
        /* fallthrough */
    default:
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
    struct walk w = { ctx, vt, user, heading_offset };
    MD_PARSER parser = {
        0,           MD_FLAG_PERMISSIVEAUTOLINKS | MD_FLAG_TABLES,
        enter_block, leave_block,
        enter_span,  leave_span,
        on_text,     NULL,
        NULL,
    };
    if (md_parse(pstrbuf(markdown), (MD_SIZE)pstrlen(markdown), &parser, &w))
        return ND_EPARSE;
    return ND_OK;
}
