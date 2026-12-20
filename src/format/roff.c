/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "format.h"
#include "md.h"
#include "transform.h"

#include <cpolyfill/ctype.h>

/* man(7) output. Markdown goes through nd_md_walk with a ROFF nd_md_vt.

   Single page: .TH, NAME, SYNOPSIS (with --synopsis), DESCRIPTION, then one
   .SH per group (ungrouped entries are under REFERENCE) with .SS per entry.
   Split: one page per entry with NAME, SYNOPSIS, DESCRIPTION, PARAMETERS,
   RETURN VALUE, ERRORS and EXCEPTIONS sections. */

struct roff {
    pstring_t *out;
    bool bol;
    bool item_first; /* suppress .PP for the first paragraph of an item */
    int depth;
    bool ordered[16];
    int counter[16];
    pstring_t link;
};

/* ---- Escaping ---------------------------------------------------------- */

static void put_text(struct roff *r, const char *p, size_t n, bool arg) {
    pstring_t *o = r->out;
    for (size_t i = 0; i < n; i++) {
        char c = p[i];
        if (r->bol && (c == '.' || c == '\'')) {
            pstrcats(o, "\\&", 2);
        }
        r->bol = false;
        switch (c) {
        case '\\':
            pstrcats(o, "\\e", 2);
            break;
        case '-':
            pstrcats(o, "\\-", 2);
            break;
        case '"':
            if (arg)
                pstrcats(o, "\\(dq", 4);
            else
                pstrcatc(o, c);
            break;
        case '\n':
            pstrcatc(o, '\n');
            r->bol = true;
            break;
        default:
            pstrcatc(o, c);
            break;
        }
    }
}

static void nl(struct roff *r) {
    if (!r->bol) {
        pstrcatc(r->out, '\n');
        r->bol = true;
    }
}

static void raw(struct roff *r, const char *s) {
    nl(r);
    pstrcats(r->out, s, 0);
    r->bol = pstrlen(r->out) && pstrbuf(r->out)[pstrlen(r->out) - 1] == '\n';
}

/* ---- Markdown events --------------------------------------------------- */

static void m_enter_block(
    void *u, enum nd_md_block t, int arg, const pstring_t *text
) {
    struct roff *r = u;
    (void)text;
    switch (t) {
    case ND_MD_PARAGRAPH:
        if (r->item_first)
            r->item_first = false;
        else
            raw(r, ".PP\n");
        break;
    case ND_MD_HEADING:
        raw(r, ".SS ");
        r->bol = false;
        (void)arg;
        break;
    case ND_MD_CODE:
        raw(r, ".PP\n.RS 4\n.nf\n");
        break;
    case ND_MD_LIST:
        if (r->depth < 16) {
            r->ordered[r->depth] = arg != 0;
            r->counter[r->depth] = arg ? arg : 0;
        }
        r->depth++;
        break;
    case ND_MD_ITEM: {
        int d = r->depth - 1;
        if (d >= 0 && d < 16 && r->ordered[d]) {
            nl(r);
            nd_printf(r->out, ".IP %d. 4\n", r->counter[d]++);
            r->bol = true;
        } else {
            raw(r, ".IP \\(bu 2\n");
        }
        r->item_first = true;
        break;
    }
    case ND_MD_QUOTE:
        raw(r, ".RS 4\n");
        break;
    case ND_MD_RULE:
        raw(r, ".PP\n\\l'\\n(.lu'\n");
        break;
    }
}

static void m_leave_block(void *u, enum nd_md_block t) {
    struct roff *r = u;
    switch (t) {
    case ND_MD_PARAGRAPH:
        nl(r);
        break;
    case ND_MD_HEADING:
        nl(r);
        break;
    case ND_MD_CODE:
        raw(r, ".fi\n.RE\n");
        break;
    case ND_MD_LIST:
        r->depth--;
        break;
    case ND_MD_ITEM:
        nl(r);
        r->item_first = false;
        break;
    case ND_MD_QUOTE:
        raw(r, ".RE\n");
        break;
    case ND_MD_RULE:
        break;
    }
}

static void m_enter_span(void *u, enum nd_md_span t, const pstring_t *text) {
    struct roff *r = u;
    switch (t) {
    case ND_MD_CODESPAN:
    case ND_MD_STRONG:
        pstrcats(r->out, "\\fB", 3);
        break;
    case ND_MD_EM:
        pstrcats(r->out, "\\fI", 3);
        break;
    case ND_MD_LINK:
        r->link = text ? *text : (pstring_t) { 0 };
        break;
    case ND_MD_IMAGE:
        break;
    }
    r->bol = false;
}

static void m_leave_span(void *u, enum nd_md_span t) {
    struct roff *r = u;
    switch (t) {
    case ND_MD_CODESPAN:
    case ND_MD_STRONG:
    case ND_MD_EM:
        pstrcats(r->out, "\\fR", 3);
        break;
    case ND_MD_LINK:
        if (!nd_empty(&r->link)) {
            pstrcats(r->out, " (", 2);
            put_text(r, pstrbuf(&r->link), pstrlen(&r->link), false);
            pstrcatc(r->out, ')');
        }
        break;
    case ND_MD_IMAGE:
        break;
    }
}

static void m_text(void *u, const pstring_t *s) {
    put_text(u, pstrbuf(s), pstrlen(s), false);
}
static void m_br(void *u) { raw(u, ".br\n"); }
static void m_soft(void *u) {
    struct roff *r = u;
    pstrcatc(r->out, '\n');
    r->bol = true;
}
static void m_raw_html(void *u, const pstring_t *s) {
    (void)u;
    (void)s;
}

static const nd_md_vt roff_vt = {
    m_enter_block, m_leave_block, m_enter_span, m_leave_span,
    m_text,        m_br,          m_soft,       m_raw_html,
};

/* `tp`: the text follows a .TP tag, so its first paragraph needs no .PP. */
static int render(nd_ctx *ctx, pstring_t *out, const pstring_t *md, bool tp) {
    if (nd_empty(md))
        return ND_OK;
    struct roff r = { out, true, tp, 0, { false }, { 0 }, { 0 } };
    nl(&r);
    int rc = nd_md_walk(ctx, md, 0, &roff_vt, &r);
    nl(&r);
    return rc;
}

/* ---- Pieces ------------------------------------------------------------ */

static void line(pstring_t *o, const char *macro, const pstring_t *text) {
    struct roff r = { o, true, false, 0, { false }, { 0 }, { 0 } };
    pstrcats(o, macro, 0);
    pstrcatc(o, ' ');
    r.bol = false;
    put_text(&r, pstrbuf(text), pstrlen(text), true);
    pstrcatc(o, '\n');
}

static void section(pstring_t *o, const char *macro, const pstring_t *title) {
    pstring_t upper = *title;
    pstrcats(o, macro, 0);
    pstrcatc(o, ' ');
    for (size_t i = 0; i < pstrlen(&upper); i++)
        pstrcatc(o, (char)pf_toupper((unsigned char)pstrbuf(&upper)[i]));
    pstrcatc(o, '\n');
}

static void sh(pstring_t *o, const char *title) {
    pstring_t t = nd_lit(title);
    section(o, ".SH", &t);
}

static void prototype(pstring_t *o, const pstring_t *proto) {
    struct roff r = { o, true, false, 0, { false }, { 0 }, { 0 } };
    pstrcats(o, ".PP\n.nf\n\\fB", 0);
    r.bol = false;
    put_text(&r, pstrbuf(proto), pstrlen(proto), false);
    pstrcats(o, "\\fR\n.fi\n", 0);
}

static void th(
    nd_ctx *ctx, pstring_t *o, const pstring_t *name, const nd_options *opts
) {
    (void)ctx;
    pstrcats(o, ".TH \"", 0);
    struct roff r = { o, false, false, 0, { false }, { 0 }, { 0 } };
    for (size_t i = 0; i < pstrlen(name); i++) {
        char c = (char)pf_toupper((unsigned char)pstrbuf(name)[i]);
        put_text(&r, &c, 1, true);
    }
    nd_printf(o, "\" \"%s\"", opts->man_section ? opts->man_section : "3");
    if (opts->man_date || opts->man_source || opts->man_manual) {
        nd_printf(o, " \"%s\"", opts->man_date ? opts->man_date : "");
        if (opts->man_source || opts->man_manual)
            nd_printf(o, " \"%s\"", opts->man_source ? opts->man_source : "");
        if (opts->man_manual)
            nd_printf(o, " \"%s\"", opts->man_manual);
    }
    pstrcatc(o, '\n');
}

static pstring_t base_name(const pstring_t *path) {
    const char *p = pstrbuf(path);
    size_t n = pstrlen(path), i = n;
    while (i && p[i - 1] != '/')
        i--;
    return nd_slice(p + i, n - i);
}

static void synopsis_includes(pstring_t *o, nd_document *doc, nd_module *only) {
    pstrcats(o, ".nf\n", 0);
    for (size_t m = 0; m < veclen(doc->modules); m++) {
        nd_module *mod = vecptr(doc->modules, m);
        if (only && mod != only)
            continue;
        pstring_t base = base_name(&mod->path);
        struct roff r = { o, false, false, 0, { false }, { 0 }, { 0 } };
        pstrcats(o, "\\fB#include <", 0);
        put_text(&r, pstrbuf(&base), pstrlen(&base), false);
        pstrcats(o, ">\\fR\n", 0);
    }
    pstrcats(o, ".fi\n", 0);
}

/* One-line plain text: Markdown emphasis and code marks are dropped. */
static void put_plain(struct roff *r, const pstring_t *s) {
    const char *p = pstrbuf(s);
    for (size_t i = 0; i < pstrlen(s); i++) {
        if (p[i] != '*' && p[i] != '`')
            put_text(r, p + i, 1, false);
    }
}

static void names_line(nd_ctx *ctx, pstring_t *o, nd_entry *e) {
    struct roff r = { o, false, false, 0, { false }, { 0 }, { 0 } };
    put_text(&r, pstrbuf(&e->name), pstrlen(&e->name), false);
    for (size_t i = 0; i < veclen(e->decls); i++) {
        nd_decl *d = vecptr(e->decls, i);
        if (pstrequal(&d->name, &e->name) || nd_empty(&d->name))
            continue;
        pstrcats(o, ", ", 2);
        put_text(&r, pstrbuf(&d->name), pstrlen(&d->name), false);
    }
    if (!nd_empty(&e->summary)) {
        pstring_t first;
        nd_format_oneline(ctx, &e->summary, &first);
        pstrcats(o, " \\- ", 0);
        put_plain(&r, &first);
    }
    pstrcatc(o, '\n');
}

/* sub: entry is a subsection of a bigger page (otherwise it is a page). */
static int emit_entry(
    nd_ctx *ctx, const nd_options *opts, pstring_t *o, nd_entry *e, bool sub
) {
    int rc;
    if (sub)
        line(o, ".SS", &e->name);

    /* with --synopsis the prototypes live in the SYNOPSIS section */
    if (!opts->synopsis && !nd_empty(&e->prototype))
        prototype(o, &e->prototype);

    if (!sub && !nd_empty(&e->content))
        sh(o, "Description");
    if ((rc = render(ctx, o, &e->content, false)))
        return rc;

    bool any = false;
    for (size_t i = 0; i < veclen(e->params); i++)
        any |= !nd_empty(&vecptr(e->params, i)->description);
    if (any) {
        if (sub)
            pstrcats(o, ".PP\n\\fBParameters\\fR\n", 0);
        else
            sh(o, "Parameters");
        for (size_t i = 0; i < veclen(e->params); i++) {
            nd_param_doc *p = vecptr(e->params, i);
            if (nd_empty(&p->description))
                continue;
            pstrcats(o, ".TP\n", 0);
            struct roff r = { o, false, false, 0, { false }, { 0 }, { 0 } };
            pstrcats(o, "\\fI", 3);
            put_text(&r, pstrbuf(&p->name), pstrlen(&p->name), false);
            pstrcats(o, "\\fR\n", 0);
            r.bol = true;
            if ((rc = render(ctx, o, &p->description, true)))
                return rc;
        }
    }

    struct {
        const char *title;
        const char *page_title;
        const pstring_t *text;
    } extra[] = {
        { "Returns", "Return value", &e->returns },
        { "Errors", "Errors", &e->errors },
        { "Throws", "Exceptions", &e->throws },
    };
    for (size_t i = 0; i < 3; i++) {
        if (nd_empty(extra[i].text))
            continue;
        if (sub) {
            nd_printf(o, ".PP\n\\fB%s\\fR\n", extra[i].title);
        } else {
            sh(o, extra[i].page_title);
        }
        if ((rc = render(ctx, o, extra[i].text, false)))
            return rc;
    }
    return ND_OK;
}

struct group_state {
    nd_ctx *ctx;
    const nd_options *opts;
    pstring_t *out;
};

static int group_cb(
    const pstring_t *group,
    nd_module *mod,
    const size_t *entries,
    size_t count,
    void *user
) {
    struct group_state *gs = user;
    pstring_t title = nd_empty(group) ? nd_lit("Reference") : *group;
    section(gs->out, ".SH", &title);
    for (size_t i = 0; i < count; i++) {
        int rc = emit_entry(
            gs->ctx, gs->opts, gs->out, vecptr(mod->entries, entries[i]), true
        );
        if (rc)
            return rc;
    }
    return ND_OK;
}

int nd_format_roff(nd_ctx *ctx, nd_document *doc, const nd_options *opts) {
    int rc;
    size_t modules = veclen(doc->modules);

    if (opts->split) {
        for (size_t m = 0; m < modules; m++) {
            nd_module *mod = vecptr(doc->modules, m);
            for (size_t i = 0; i < veclen(mod->entries); i++) {
                nd_entry *e = vecptr(mod->entries, i);
                pstring_t page;
                if (nd_buf(ctx, &page))
                    return ND_ENOMEM;
                nd_format_header(ctx, opts, &page);
                th(ctx, &page, &e->name, opts);
                pstring_t t = nd_lit("Name");
                section(&page, ".SH", &t);
                names_line(ctx, &page, e);
                if (opts->synopsis) {
                    t = nd_lit("Synopsis");
                    section(&page, ".SH", &t);
                    synopsis_includes(&page, doc, mod);
                    if (!nd_empty(&e->prototype))
                        prototype(&page, &e->prototype);
                }
                if ((rc = emit_entry(ctx, opts, &page, e, false)))
                    return rc;
                nd_format_footer(ctx, opts, &page);

                pstring_t file;
                if (nd_buf(ctx, &file))
                    return ND_ENOMEM;
                if (modules > 1)
                    nd_printf(&file, "%P-", &mod->id);
                nd_printf(
                    &file,
                    "%P.%s",
                    &e->id,
                    opts->man_section ? opts->man_section : "3"
                );
                if ((rc = nd_format_write(
                         ctx, opts->output, nd_cstr(ctx, &file), &page
                     )))
                    return rc;
            }
        }
        return ND_OK;
    }

    pstring_t out;
    if (nd_buf(ctx, &out))
        return ND_ENOMEM;
    pstring_t title = nd_format_title(doc, opts);
    nd_format_header(ctx, opts, &out);
    th(ctx, &out, &title, opts);

    pstring_t t = nd_lit("Name");
    section(&out, ".SH", &t);
    {
        struct roff r = { &out, false, false, 0, { false }, { 0 }, { 0 } };
        put_text(&r, pstrbuf(&title), pstrlen(&title), false);
        pstring_t summary = { 0 };
        if (modules >= 1)
            nd_format_oneline(ctx, &vecptr(doc->modules, 0)->content, &summary);
        if (nd_empty(&summary))
            summary = nd_lit("API reference");
        pstrcats(&out, " \\- ", 0);
        put_plain(&r, &summary);
        pstrcatc(&out, '\n');
    }

    if (opts->synopsis) {
        t = nd_lit("Synopsis");
        section(&out, ".SH", &t);
        synopsis_includes(&out, doc, NULL);
        for (size_t m = 0; m < modules; m++) {
            nd_module *mod = vecptr(doc->modules, m);
            for (size_t i = 0; i < veclen(mod->entries); i++) {
                nd_entry *e = vecptr(mod->entries, i);
                if (!nd_empty(&e->prototype))
                    prototype(&out, &e->prototype);
            }
        }
    }

    bool described = false;
    for (size_t m = 0; m < modules; m++)
        described |= !nd_empty(&vecptr(doc->modules, m)->content);
    if (described) {
        t = nd_lit("Description");
        section(&out, ".SH", &t);
        for (size_t m = 0; m < modules; m++) {
            nd_module *mod = vecptr(doc->modules, m);
            if (modules > 1 && !nd_empty(&mod->content))
                line(&out, ".SS", &mod->name);
            if ((rc = render(ctx, &out, &mod->content, false)))
                return rc;
        }
    }

    struct group_state gs = { ctx, opts, &out };
    for (size_t m = 0; m < modules; m++) {
        if ((rc = nd_format_each_group(
                 ctx, vecptr(doc->modules, m), group_cb, &gs
             )))
            return rc;
    }
    nd_format_footer(ctx, opts, &out);
    return nd_format_write(ctx, NULL, opts->output, &out);
}
