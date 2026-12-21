/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "format.h"
#include "md.h"

#include <cpolyfill/ctype.h>
#include <cpolyfill/fs.h>

/* man(7) output. Markdown goes through nd_md_walk with a ROFF nd_md_vt.

   Single page: .TH, NAME, SYNOPSIS (with --synopsis), DESCRIPTION, then one
   .SH per group (ungrouped entries are under REFERENCE) with .SS per entry.
   Split: one page per entry with NAME, SYNOPSIS, DESCRIPTION, PARAMETERS,
   RETURN VALUE, ERRORS, EXCEPTIONS, HISTORY and SEE ALSO sections.

   Indentation: the first paragraph of a list item follows its .IP tag, the
   next ones use an empty tag, and any other block goes between .RS and .RE. */

struct roff {
    nd_ctx *ctx;
    pstring_t *out;
    bool bol;
    bool item_first; /* the next paragraph directly follows a tag */
    bool tagged;     /* the whole text belongs to a .TP tag */
    int depth;
    bool ordered[16];
    int counter[16];
    pstring_t link;

    /* Tables start with the format of their columns, which is only known
       after the header row, so the rows are collected in `table`. */
    pstring_t *page;
    pstring_t table, header_format, row_format;
    int column;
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

/* Writes requests, which have to start on their own line. */
static void raw(struct roff *r, const char *s) {
    nl(r);
    pstrcats(r->out, s, 0);
    r->bol = pstrlen(r->out) && pstrbuf(r->out)[pstrlen(r->out) - 1] == '\n';
}

/* Width of the innermost list's tags. */
static int item_width(const struct roff *r) {
    return r->depth <= 16 && r->ordered[r->depth - 1] ? 4 : 2;
}

/* Moves the margin to the text of the current item, for blocks inside of it. */
static void nest(struct roff *r) {
    if (r->depth > 0) {
        nl(r);
        nd_printf(r->out, ".RS %d\n", item_width(r));
    } else if (r->tagged) {
        raw(r, ".RS\n");
    }
    r->item_first = false;
}

static void unnest(struct roff *r) {
    if (r->depth > 0 || r->tagged)
        raw(r, ".RE\n");
}

static void paragraph(struct roff *r) {
    if (r->item_first) {
        r->item_first = false;
    } else if (r->depth > 0) {
        nl(r);
        nd_printf(r->out, ".IP \"\" %d\n", item_width(r));
    } else {
        raw(r, r->tagged ? ".IP\n" : ".PP\n");
    }
}

static void table_begin(struct roff *r) {
    nest(r);
    nl(r);
    r->page = r->out;
    r->out = &r->table;
    nd_buf(r->ctx, &r->table);
    nd_buf(r->ctx, &r->header_format);
    nd_buf(r->ctx, &r->row_format);
}

static void table_end(struct roff *r) {
    r->out = r->page;
    r->bol = true;
    nd_printf(
        r->out,
        ".PP\n.TS\nallbox;\n%P\n%P.\n%P.TE\n",
        &r->header_format,
        &r->row_format,
        &r->table
    );
    unnest(r);
}

static void cell_begin(struct roff *r, int arg) {
    if (arg & ND_MD_HEADER) {
        char align = "llcr"[arg & 3];
        nd_printf(&r->header_format, "%cb ", align);
        nd_printf(&r->row_format, "%c ", align);
    }
    if (r->column++ > 0)
        pstrcatc(r->out, '\t');
    pstrcats(r->out, "T{\n", 0);
    r->bol = true;
}

/* ---- Markdown events --------------------------------------------------- */

static void m_enter_block(
    void *u, enum nd_md_block t, int arg, const pstring_t *text
) {
    struct roff *r = u;
    (void)text;
    switch (t) {
    case ND_MD_PARAGRAPH:
        paragraph(r);
        break;
    case ND_MD_HEADING:
        raw(r, ".SS ");
        r->bol = false;
        break;
    case ND_MD_CODE:
        nest(r);
        raw(r, ".PP\n.RS 4\n.nf\n");
        break;
    case ND_MD_LIST:
        nest(r);
        if (r->depth < 16) {
            r->ordered[r->depth] = arg != ND_MD_BULLET;
            r->counter[r->depth] = arg;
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
        r->item_first = false;
        break;
    case ND_MD_RULE:
        raw(r, ".PP\n\\l'\\n(.lu'\n");
        break;
    case ND_MD_TABLE:
        table_begin(r);
        break;
    case ND_MD_ROW:
        r->column = 0;
        break;
    case ND_MD_CELL:
        cell_begin(r, arg);
        break;
    }
}

static void m_leave_block(void *u, enum nd_md_block t) {
    struct roff *r = u;
    switch (t) {
    case ND_MD_PARAGRAPH:
    case ND_MD_HEADING:
        nl(r);
        break;
    case ND_MD_CODE:
        raw(r, ".fi\n.RE\n");
        unnest(r);
        break;
    case ND_MD_LIST:
        r->depth--;
        unnest(r);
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
    case ND_MD_TABLE:
        table_end(r);
        break;
    case ND_MD_ROW:
        nl(r);
        break;
    case ND_MD_CELL:
        raw(r, "T}");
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
        r->link = *text;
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

/* `tagged`: the text follows a .TP tag. */
static int render(
    nd_ctx *ctx, pstring_t *out, const pstring_t *md, bool tagged
) {
    if (nd_empty(md))
        return ND_OK;
    struct roff r = {
        .ctx = ctx,
        .out = out,
        .bol = true,
        .item_first = tagged,
        .tagged = tagged,
    };
    int rc = nd_md_walk(ctx, md, 0, &roff_vt, &r);
    nl(&r);
    return rc;
}

/* ---- Pieces ------------------------------------------------------------ */

/* Escaped text in the middle of a line. */
static void put(pstring_t *o, const pstring_t *text) {
    struct roff r = { .out = o };
    put_text(&r, pstrbuf(text), pstrlen(text), false);
}

/* Text inside of a quoted macro argument. */
static void put_arg(pstring_t *o, const char *text) {
    struct roff r = { .out = o };
    pstrcats(o, " \"", 2);
    put_text(&r, text, strlen(text), true);
    pstrcatc(o, '"');
}

static void put_upper(pstring_t *o, const pstring_t *text) {
    struct roff r = { .out = o };
    for (size_t i = 0; i < pstrlen(text); i++) {
        char c = (char)pf_toupper((unsigned char)pstrbuf(text)[i]);
        put_text(&r, &c, 1, true);
    }
}

static void subsection(pstring_t *o, const pstring_t *title) {
    pstrcats(o, ".SS ", 0);
    put(o, title);
    pstrcatc(o, '\n');
}

static void section(pstring_t *o, const pstring_t *title) {
    pstrcats(o, ".SH ", 0);
    put_upper(o, title);
    pstrcatc(o, '\n');
}

static void sh(pstring_t *o, const char *title) {
    pstring_t t = nd_lit(title);
    section(o, &t);
}

static void prototype(pstring_t *o, const pstring_t *proto) {
    pstrcats(o, ".PP\n.nf\n\\fB", 0);
    put(o, proto);
    pstrcats(o, "\\fR\n.fi\n", 0);
}

static void th(pstring_t *o, const pstring_t *name, const nd_options *opts) {
    pstrcats(o, ".TH \"", 0);
    put_upper(o, name);
    pstrcatc(o, '"');
    put_arg(o, opts->man_section);

    /* optional arguments are positional: the last one given decides */
    const char *args[] = { opts->man_date, opts->man_source, opts->man_manual };
    size_t count = 3;
    while (count && !args[count - 1])
        count--;
    for (size_t i = 0; i < count; i++)
        put_arg(o, args[i] ? args[i] : "");
    pstrcatc(o, '\n');
}

static char *normalize(nd_ctx *ctx, const char *path) {
    size_t size = strlen(path) + 2; /* an empty path becomes "." */
    char *buf = allocate(ctx->alloc, size);
    if (!buf || pf_path_normalize(buf, size, path) < 0)
        return NULL;
    for (char *c = buf; *c; c++) {
        if (pf_path_is_sep((unsigned char)*c))
            *c = '/';
    }
    return buf;
}

/* Path of the header relative to --include-dir, or NULL if it's not there. */
static const char *include_path(
    nd_ctx *ctx, const nd_options *opts, nd_module *mod
) {
    const char *dir = normalize(ctx, opts->include_dir);
    const char *path = normalize(ctx, nd_cstr(ctx, &mod->path));
    if (!dir || !path)
        return NULL;
    if (strcmp(dir, ".") == 0) {
        bool outside = pf_path_is_absolute(path)
            || strncmp(path, "../", 3) == 0;
        return outside ? NULL : path;
    }
    size_t len = strlen(dir);
    if (strncmp(path, dir, len) != 0)
        return NULL;
    if (dir[len - 1] == '/') /* a root */
        return path + len;
    return path[len] == '/' ? path + len + 1 : NULL;
}

static void include(
    nd_ctx *ctx, const nd_options *opts, pstring_t *o, nd_module *mod
) {
    const char *path = NULL;
    size_t len = 0;
    if (opts->include_dir && (path = include_path(ctx, opts, mod)))
        len = strlen(path);
    if (!path)
        path = pf_path_basename(pstrbuf(&mod->path), &len);
    pstring_t name = nd_slice(path, len);
    pstrcats(o, "\\fB#include <", 0);
    put(o, &name);
    pstrcats(o, ">\\fR\n", 0);
}

/* One-line plain text: Markdown emphasis and code marks are dropped. */
static void put_plain(pstring_t *o, const pstring_t *s) {
    struct roff r = { .out = o };
    const char *p = pstrbuf(s);
    for (size_t i = 0; i < pstrlen(s); i++) {
        if (p[i] != '*' && p[i] != '`')
            put_text(&r, p + i, 1, false);
    }
}

static void names_line(nd_ctx *ctx, pstring_t *o, nd_entry *e) {
    put(o, &e->name);
    for (size_t i = 0; i < veclen(e->decls); i++) {
        nd_decl *d = vecptr(e->decls, i);
        if (pstrequal(&d->name, &e->name) || nd_empty(&d->name))
            continue;
        pstrcats(o, ", ", 2);
        put(o, &d->name);
    }
    if (!nd_empty(&e->summary)) {
        pstring_t first;
        nd_format_oneline(ctx, &e->summary, &first);
        pstrcats(o, " \\- ", 0);
        put_plain(o, &first);
    }
    pstrcatc(o, '\n');
}

/* Title of a part of an entry: a bold line if the entry is a subsection of a
   bigger page (`sub`), or a section if it has its own page. */
static void part(
    pstring_t *o, bool sub, const char *title, const char *man_title
) {
    if (sub)
        nd_printf(o, ".PP\n\\fB%s\\fR\n", title);
    else
        sh(o, man_title);
}

static int definitions(
    nd_ctx *ctx,
    pstring_t *o,
    bool sub,
    const char *title,
    vec(nd_param_doc) items
) {
    if (!nd_format_any_described(items))
        return ND_OK;
    part(o, sub, title, title);
    for (size_t i = 0; i < veclen(items); i++) {
        nd_param_doc *p = vecptr(items, i);
        if (nd_empty(&p->description))
            continue;
        pstrcats(o, ".TP\n\\fI", 0);
        put(o, &p->name);
        pstrcats(o, "\\fR\n", 0);
        int rc = render(ctx, o, &p->description, true);
        if (rc)
            return rc;
    }
    return ND_OK;
}

static int emit_entry(
    nd_ctx *ctx, const nd_options *opts, pstring_t *o, nd_entry *e, bool sub
) {
    int rc;
    if (sub)
        subsection(o, &e->name);

    /* with --synopsis the prototypes live in the SYNOPSIS section */
    if (!opts->synopsis && !nd_empty(&e->prototype))
        prototype(o, &e->prototype);

    if (!nd_empty(&e->deprecated)) {
        part(o, sub, "Deprecated", "Deprecated");
        if ((rc = render(ctx, o, &e->deprecated, false)))
            return rc;
    }
    if (!sub && !nd_empty(&e->content))
        sh(o, "Description");
    if ((rc = render(ctx, o, &e->content, false))
        || (rc = definitions(ctx, o, sub, "Parameters", e->params))
        || (rc = definitions(
                ctx,
                o,
                sub,
                e->kind == ND_DECL_ENUM ? "Values" : "Members",
                e->members
            )))
        return rc;

    nd_section sections[ND_SECTION_COUNT];
    nd_format_sections(e, sections);
    for (size_t i = 0; i < ND_SECTION_COUNT; i++) {
        if (nd_empty(sections[i].text))
            continue;
        part(o, sub, sections[i].title, sections[i].man_title);
        if ((rc = render(ctx, o, sections[i].text, false)))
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
    section(gs->out, &title);
    for (size_t i = 0; i < count; i++) {
        int rc = emit_entry(
            gs->ctx, gs->opts, gs->out, vecptr(mod->entries, entries[i]), true
        );
        if (rc)
            return rc;
    }
    return ND_OK;
}

/* Writes a finished page. man only runs tbl if the first line asks for it. */
static int write_page(
    nd_ctx *ctx, const char *dir, const char *path, const pstring_t *page
) {
    if (!pstrstr(page, PSTR("\n.TS\n")))
        return nd_format_write(ctx, dir, path, page);
    pstring_t out;
    if (nd_buf(ctx, &out))
        return ND_ENOMEM;
    nd_printf(&out, "'\\\" t\n%P", page);
    return nd_format_write(ctx, dir, path, &out);
}

static int write_entry_page(
    nd_ctx *ctx,
    const nd_options *opts,
    nd_module *mod,
    nd_entry *e,
    bool qualified
) {
    pstring_t page, file;
    if (nd_buf(ctx, &page) || nd_buf(ctx, &file))
        return ND_ENOMEM;
    nd_format_header(ctx, opts, &page);
    th(&page, &e->name, opts);
    sh(&page, "Name");
    names_line(ctx, &page, e);
    if (opts->synopsis) {
        sh(&page, "Synopsis");
        pstrcats(&page, ".nf\n", 0);
        include(ctx, opts, &page, mod);
        pstrcats(&page, ".fi\n", 0);
        if (!nd_empty(&e->prototype))
            prototype(&page, &e->prototype);
    }
    int rc = emit_entry(ctx, opts, &page, e, false);
    if (rc)
        return rc;
    nd_format_footer(ctx, opts, &page);

    if (qualified)
        nd_printf(&file, "%P-", &mod->id);
    nd_printf(&file, "%P.%s", &e->id, opts->man_section);
    return write_page(ctx, opts->output, nd_cstr(ctx, &file), &page);
}

static void single_name(
    nd_ctx *ctx,
    const nd_options *opts,
    pstring_t *o,
    nd_document *doc,
    const pstring_t *title
) {
    pstring_t summary = { 0 };
    sh(o, "Name");
    if (opts->man_name) { /* the title describes the page */
        pstring_t name = nd_lit(opts->man_name);
        put(o, &name);
        pstrcats(o, " \\- ", 0);
        put_plain(o, title);
        pstrcatc(o, '\n');
        return;
    }
    put(o, title);
    if (veclen(doc->modules) > 0)
        nd_format_oneline(ctx, &vecptr(doc->modules, 0)->content, &summary);
    if (nd_empty(&summary))
        summary = nd_lit("API reference");
    pstrcats(o, " \\- ", 0);
    put_plain(o, &summary);
    pstrcatc(o, '\n');
}

static void single_synopsis(
    nd_ctx *ctx, const nd_options *opts, pstring_t *o, nd_document *doc
) {
    sh(o, "Synopsis");
    pstrcats(o, ".nf\n", 0);
    for (size_t m = 0; m < veclen(doc->modules); m++)
        include(ctx, opts, o, vecptr(doc->modules, m));
    pstrcats(o, ".fi\n", 0);
    for (size_t m = 0; m < veclen(doc->modules); m++) {
        nd_module *mod = vecptr(doc->modules, m);
        for (size_t i = 0; i < veclen(mod->entries); i++) {
            nd_entry *e = vecptr(mod->entries, i);
            if (!nd_empty(&e->prototype))
                prototype(o, &e->prototype);
        }
    }
}

static int single_description(nd_ctx *ctx, pstring_t *o, nd_document *doc) {
    bool titled = false;
    for (size_t m = 0; m < veclen(doc->modules); m++) {
        nd_module *mod = vecptr(doc->modules, m);
        if (nd_empty(&mod->content))
            continue;
        if (!titled)
            sh(o, "Description");
        titled = true;
        if (veclen(doc->modules) > 1)
            subsection(o, &mod->name);
        int rc = render(ctx, o, &mod->content, false);
        if (rc)
            return rc;
    }
    return ND_OK;
}

static int write_single_page(
    nd_ctx *ctx, nd_document *doc, const nd_options *opts
) {
    pstring_t out;
    if (nd_buf(ctx, &out))
        return ND_ENOMEM;
    pstring_t title = nd_format_title(doc, opts);
    nd_format_header(ctx, opts, &out);
    pstring_t name = opts->man_name ? nd_lit(opts->man_name) : title;
    th(&out, &name, opts);
    single_name(ctx, opts, &out, doc, &title);
    if (opts->synopsis)
        single_synopsis(ctx, opts, &out, doc);
    int rc = single_description(ctx, &out, doc);

    struct group_state gs = { ctx, opts, &out };
    for (size_t m = 0; rc == ND_OK && m < veclen(doc->modules); m++)
        rc = nd_format_each_group(ctx, vecptr(doc->modules, m), group_cb, &gs);
    if (rc)
        return rc;
    nd_format_footer(ctx, opts, &out);
    return write_page(ctx, NULL, opts->output, &out);
}

int nd_format_roff(nd_ctx *ctx, nd_document *doc, const nd_options *opts) {
    size_t modules = veclen(doc->modules);
    for (size_t m = 0; opts->synopsis && opts->include_dir && m < modules;
         m++) {
        nd_module *mod = vecptr(doc->modules, m);
        const char *path = nd_cstr(ctx, &mod->path);
        if (!include_path(ctx, opts, mod))
            nd_warn(
                ctx,
                (nd_loc) { path, 0 },
                "not inside of '%s'",
                opts->include_dir
            );
    }

    if (!opts->split)
        return write_single_page(ctx, doc, opts);

    for (size_t m = 0; m < modules; m++) {
        nd_module *mod = vecptr(doc->modules, m);
        for (size_t i = 0; i < veclen(mod->entries); i++) {
            nd_entry *e = vecptr(mod->entries, i);
            int rc = write_entry_page(ctx, opts, mod, e, modules > 1);
            if (rc)
                return rc;
        }
    }
    return ND_OK;
}
