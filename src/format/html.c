/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "format.h"
#include "md.h"

/* Self-contained pages (embedded CSS, no JS). Header/footer files are inserted
   verbatim inside <body>. Content goes through nd_md_walk with an HTML
   nd_md_vt; prototypes are escaped with the pstring "html" encoding. Split mode
   writes index.html with a module list and one page per module. */

static const char default_css[]
    = ":root{color-scheme:light dark;--bg:#fff;--fg:#1f2328;--muted:#656d76;"
      "--line:#d0d7de;--code:#f6f8fa;--link:#0969da}"
      "@media(prefers-color-scheme:dark){:root{--bg:#0d1117;--fg:#e6edf3;"
      "--muted:#8b949e;--line:#30363d;--code:#161b22;--link:#58a6ff}}"
      "*{box-sizing:border-box}"
      "body{margin:0;background:var(--bg);color:var(--fg);"
      "font:16px/1.55 system-ui,-apple-system,Segoe UI,sans-serif}"
      "a{color:var(--link)}"
      ".layout{display:flex;gap:2rem;max-width:80rem;margin:0 "
      "auto;padding:1rem}"
      "nav.toc{flex:0 0 16rem;position:sticky;top:1rem;align-self:flex-start;"
      "max-height:calc(100vh - 2rem);overflow:auto;font-size:.9rem}"
      "nav.toc ul{list-style:none;margin:0;padding-left:.8rem}"
      "nav.toc>ul{padding-left:0}"
      "main{flex:1;min-width:0}"
      "pre,code{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,"
      "monospace;"
      "font-size:.9em}"
      "code{background:var(--code);padding:.1em .3em;border-radius:4px}"
      "pre{background:var(--code);border:1px solid "
      "var(--line);border-radius:6px;"
      "padding:.8rem 1rem;overflow:auto}"
      "pre code{background:none;padding:0}"
      "section.entry{border-top:1px solid var(--line);padding-top:.5rem;"
      "margin-top:1.5rem}"
      ".kind{font-size:.7em;color:var(--muted);font-weight:400;margin-left:."
      "5em}"
      "h3 a.anchor,h4 a.anchor{color:inherit;text-decoration:none}"
      "dl.params dt{font-weight:600;margin-top:.5rem}"
      "dl.params dd{margin:0 0 0 1.5rem}"
      "dl.params dd p{margin:.2rem 0}"
      ".label{font-weight:600;margin:.8rem 0 .2rem}"
      "a code{color:inherit}"
      "table{border-collapse:collapse}"
      "th,td{border:1px solid var(--line);padding:.3rem .6rem}"
      "@media(max-width:50rem){.layout{display:block}nav.toc{position:static;"
      "max-height:none}}";

struct html_state {
    nd_ctx *ctx;
    const nd_options *opts;
    nd_links links;
    pstring_t *out;
    int level;
};

/* ---- Markdown rendering ------------------------------------------------ */

struct render {
    struct html_state *st;
    pstring_t *out;
    bool ordered[32];
    int depth;
    int heading; /* level of the open heading, they can't nest */
    bool header; /* the open table cell is a header */
    int images;  /* inside of alt="", where only text is allowed */
    int links;   /* inside of a link, which can't contain another */
    bool code;   /* inside of a code span, collected in `code_text` */
    pstring_t code_text;
};

static void esc(pstring_t *o, const pstring_t *s) {
    if (!nd_empty(s))
        pstrenc(o, s, "html");
}

static void r_enter_block(
    void *u, enum nd_md_block t, int arg, const pstring_t *text
) {
    static const char *const align[] = { "", "left", "center", "right" };
    struct render *r = u;
    pstring_t *o = r->out;
    switch (t) {
    case ND_MD_PARAGRAPH:
        pstrcats(o, "<p>", 0);
        break;
    case ND_MD_HEADING:
        r->heading = arg;
        nd_printf(o, "<h%d>", arg);
        break;
    case ND_MD_CODE:
        if (!nd_empty(text)) {
            pstrcats(o, "<pre><code class=\"language-", 0);
            esc(o, text);
            pstrcats(o, "\">", 0);
        } else {
            pstrcats(o, "<pre><code>", 0);
        }
        break;
    case ND_MD_LIST:
        if (r->depth < 32)
            r->ordered[r->depth] = arg != ND_MD_BULLET;
        r->depth++;
        if (arg == ND_MD_BULLET)
            pstrcats(o, "<ul>\n", 0);
        else if (arg == 1)
            pstrcats(o, "<ol>\n", 0);
        else
            nd_printf(o, "<ol start=\"%d\">\n", arg);
        break;
    case ND_MD_ITEM:
        pstrcats(o, "<li>", 0);
        break;
    case ND_MD_QUOTE:
        pstrcats(o, "<blockquote>\n", 0);
        break;
    case ND_MD_RULE:
        pstrcats(o, "<hr>\n", 0);
        break;
    case ND_MD_TABLE:
        pstrcats(o, "<table>\n", 0);
        break;
    case ND_MD_ROW:
        pstrcats(o, "<tr>", 0);
        break;
    case ND_MD_CELL:
        r->header = arg & ND_MD_HEADER;
        arg &= ~ND_MD_HEADER;
        pstrcats(o, r->header ? "<th" : "<td", 0);
        if (arg != ND_MD_DEFAULT)
            nd_printf(o, " style=\"text-align:%s\"", align[arg]);
        pstrcatc(o, '>');
        break;
    }
}

static void r_leave_block(void *u, enum nd_md_block t) {
    struct render *r = u;
    pstring_t *o = r->out;
    switch (t) {
    case ND_MD_PARAGRAPH:
        pstrcats(o, "</p>\n", 0);
        break;
    case ND_MD_HEADING:
        nd_printf(o, "</h%d>\n", r->heading);
        break;
    case ND_MD_CODE:
        pstrcats(o, "</code></pre>\n", 0);
        break;
    case ND_MD_LIST:
        r->depth--;
        pstrcats(
            o, r->depth < 32 && r->ordered[r->depth] ? "</ol>\n" : "</ul>\n", 0
        );
        break;
    case ND_MD_ITEM:
        pstrcats(o, "</li>\n", 0);
        break;
    case ND_MD_QUOTE:
        pstrcats(o, "</blockquote>\n", 0);
        break;
    case ND_MD_RULE:
        break;
    case ND_MD_TABLE:
        pstrcats(o, "</table>\n", 0);
        break;
    case ND_MD_ROW:
        pstrcats(o, "</tr>\n", 0);
        break;
    case ND_MD_CELL:
        pstrcats(o, r->header ? "</th>" : "</td>", 0);
        break;
    }
}

static void r_enter_span(void *u, enum nd_md_span t, const pstring_t *text) {
    struct render *r = u;
    pstring_t *o = r->out;
    if (r->images > 0) {
        r->images += t == ND_MD_IMAGE;
        return;
    }
    switch (t) {
    case ND_MD_CODESPAN:
        r->code = nd_buf(r->st->ctx, &r->code_text) == ND_OK;
        break;
    case ND_MD_EM:
        pstrcats(o, "<em>", 0);
        break;
    case ND_MD_STRONG:
        pstrcats(o, "<strong>", 0);
        break;
    case ND_MD_LINK:
        r->links++;
        pstrcats(o, "<a href=\"", 0);
        esc(o, text);
        pstrcats(o, "\">", 0);
        break;
    case ND_MD_IMAGE:
        r->images++;
        pstrcats(o, "<img src=\"", 0);
        esc(o, text);
        pstrcats(o, "\" alt=\"", 0);
        break;
    }
}

/* Code spans that name an entry link to it. */
static void write_code_span(struct render *r) {
    pstring_t *o = r->out;
    pstring_t href;
    if (nd_buf(r->st->ctx, &href))
        return;
    bool link = r->links == 0
        && nd_format_href(&r->st->links, &r->code_text, &href);
    if (link)
        nd_printf(o, "<a href=\"%P\">", &href);
    pstrcats(o, "<code>", 0);
    esc(o, &r->code_text);
    pstrcats(o, link ? "</code></a>" : "</code>", 0);
}

static void r_leave_span(void *u, enum nd_md_span t) {
    struct render *r = u;
    pstring_t *o = r->out;
    if (r->images > 0) {
        if (t == ND_MD_IMAGE && --r->images == 0)
            pstrcats(o, "\">", 0);
        return;
    }
    switch (t) {
    case ND_MD_CODESPAN:
        r->code = false;
        write_code_span(r);
        break;
    case ND_MD_EM:
        pstrcats(o, "</em>", 0);
        break;
    case ND_MD_STRONG:
        pstrcats(o, "</strong>", 0);
        break;
    case ND_MD_LINK:
        r->links--;
        pstrcats(o, "</a>", 0);
        break;
    case ND_MD_IMAGE:
        break;
    }
}

static void r_text(void *u, const pstring_t *s) {
    struct render *r = u;
    if (r->code)
        pstrcat(&r->code_text, s);
    else
        esc(r->out, s);
}

static void r_br(void *u) {
    struct render *r = u;
    pstrcats(r->out, r->images ? " " : "<br>\n", 0);
}

static void r_soft(void *u) {
    struct render *r = u;
    pstrcatc(r->code ? &r->code_text : r->out, r->code ? ' ' : '\n');
}

static void r_raw(void *u, const pstring_t *s) {
    struct render *r = u;
    if (r->images == 0)
        pstrcat(r->out, s);
}

static const nd_md_vt html_vt = {
    r_enter_block, r_leave_block, r_enter_span, r_leave_span,
    r_text,        r_br,          r_soft,       r_raw,
};

static int render_md(struct html_state *st, const pstring_t *md, int offset) {
    if (nd_empty(md))
        return ND_OK;
    struct render r = { .st = st, .out = st->out };
    return nd_md_walk(st->ctx, md, offset, &html_vt, &r);
}

/* ---- Page pieces ----------------------------------------------------- */

static void page_begin(
    struct html_state *st,
    pstring_t *o,
    const pstring_t *title,
    const pstring_t *nav
) {
    nd_printf(
        o,
        "<!doctype html>\n<html lang=\"en\">\n<head>\n<meta "
        "charset=\"utf-8\">\n"
        "<meta name=\"viewport\" content=\"width=device-width, "
        "initial-scale=1\">\n<title>"
    );
    esc(o, title);
    nd_printf(o, "</title>\n<style>\n%s\n", default_css);
    if (st->opts->css_file && pstrreadall(o, st->opts->css_file))
        nd_warn(
            st->ctx, (nd_loc) { st->opts->css_file, 0 }, "cannot read file"
        );
    pstrcats(o, "\n</style>\n</head>\n<body>\n", 0);
    nd_format_header(st->ctx, st->opts, o);
    pstrcats(o, "<div class=\"layout\">\n", 0);
    if (!nd_empty(nav))
        nd_printf(o, "<nav class=\"toc\">\n%P</nav>\n", nav);
    pstrcats(o, "<main>\n", 0);
}

static void page_end(struct html_state *st, pstring_t *o) {
    pstrcats(o, "</main>\n</div>\n", 0);
    nd_format_footer(st->ctx, st->opts, o);
    pstrcats(o, "</body>\n</html>\n", 0);
}

static const char *kind_label(enum nd_decl_kind kind) {
    switch (kind) {
    case ND_DECL_MACRO_FUNC:
        return "macro";
    case ND_DECL_UNKNOWN:
        return "";
    default:
        return nd_kind_name(kind);
    }
}

static int labeled(
    struct html_state *st, const char *label, const pstring_t *text
) {
    if (nd_empty(text))
        return ND_OK;
    nd_printf(st->out, "<div class=\"label\">%s</div>\n", label);
    return render_md(st, text, 0);
}

static int definitions(
    struct html_state *st, const char *label, vec(nd_param_doc) items
) {
    pstring_t *o = st->out;
    if (!nd_format_any_described(items))
        return ND_OK;
    nd_printf(
        o, "<div class=\"label\">%s</div>\n<dl class=\"params\">\n", label
    );
    for (size_t i = 0; i < veclen(items); i++) {
        nd_param_doc *p = vecptr(items, i);
        if (nd_empty(&p->description))
            continue;
        pstrcats(o, "<dt><code>", 0);
        esc(o, &p->name);
        pstrcats(o, "</code></dt>\n<dd>", 0);
        int rc = render_md(st, &p->description, 0);
        if (rc)
            return rc;
        pstrcats(o, "</dd>\n", 0);
    }
    pstrcats(o, "</dl>\n", 0);
    return ND_OK;
}

static int write_entry(
    struct html_state *st, nd_module *mod, nd_entry *e, int level
) {
    pstring_t *o = st->out;
    int rc;
    level = level > 6 ? 6 : level;
    st->links.entry = e;

    pstrcats(o, "<section class=\"entry\" id=\"", 0);
    nd_format_anchor(&st->links, mod, e, o);
    nd_printf(o, "\">\n<h%d><a class=\"anchor\" href=\"#", level);
    nd_format_anchor(&st->links, mod, e, o);
    pstrcats(o, "\"><code>", 0);
    esc(o, &e->name);
    nd_printf(
        o,
        "</code></a><span class=\"kind\">%s</span></h%d>\n",
        kind_label(e->kind),
        level
    );

    if (!nd_empty(&e->prototype)) {
        pstrcats(o, "<pre class=\"prototype\"><code>", 0);
        esc(o, &e->prototype);
        pstrcats(o, "</code></pre>\n", 0);
    }
    if ((rc = labeled(st, "Deprecated", &e->deprecated))
        || (rc = render_md(st, &e->content, level))
        || (rc = definitions(st, "Parameters", e->params))
        || (rc = definitions(
                st, e->kind == ND_DECL_ENUM ? "Values" : "Members", e->members
            )))
        return rc;

    nd_section sections[ND_SECTION_COUNT];
    nd_format_sections(e, sections);
    for (size_t i = 0; i < ND_SECTION_COUNT; i++) {
        if ((rc = labeled(st, sections[i].title, sections[i].text)))
            return rc;
    }
    pstrcats(o, "</section>\n", 0);
    st->links.entry = NULL;
    return ND_OK;
}

static int group_cb(
    const pstring_t *group,
    nd_module *mod,
    const size_t *entries,
    size_t count,
    void *user
) {
    struct html_state *st = user;
    int entry_level = st->level + 1;
    if (!nd_empty(group)) {
        nd_printf(st->out, "<h%d>", st->level);
        esc(st->out, group);
        nd_printf(st->out, "</h%d>\n", st->level);
    } else {
        entry_level = st->level;
    }
    for (size_t i = 0; i < count; i++) {
        int rc = write_entry(
            st, mod, vecptr(mod->entries, entries[i]), entry_level
        );
        if (rc)
            return rc;
    }
    return ND_OK;
}

static int write_module(
    struct html_state *st, nd_module *mod, int level, bool heading
) {
    pstring_t *o = st->out;
    st->links.module = mod;
    if (heading) {
        nd_printf(o, "<h%d id=\"%P\">", level, &mod->id);
        esc(o, &mod->name);
        nd_printf(o, "</h%d>\n", level);
    }
    int rc = render_md(st, &mod->content, level);
    if (rc)
        return rc;
    st->level = level + 1;
    return nd_format_each_group(st->ctx, mod, group_cb, st);
}

/* ---- Documents ------------------------------------------------------- */

static void nav_entries(struct html_state *st, pstring_t *nav, nd_module *mod) {
    if (!st->opts->toc || veclen(mod->entries) == 0)
        return;
    pstrcats(nav, "<ul>\n", 0);
    for (size_t i = 0; i < veclen(mod->entries); i++) {
        nd_entry *e = vecptr(mod->entries, i);
        pstrcats(nav, "<li><a href=\"#", 0);
        nd_format_anchor(&st->links, mod, e, nav);
        pstrcats(nav, "\"><code>", 0);
        esc(nav, &e->name);
        pstrcats(nav, "</code></a></li>\n", 0);
    }
    pstrcats(nav, "</ul>\n", 0);
}

static int write_module_page(struct html_state *st, nd_module *mod) {
    pstring_t page, nav, file;
    if (nd_buf(st->ctx, &page) || nd_buf(st->ctx, &nav)
        || nd_buf(st->ctx, &file))
        return ND_ENOMEM;
    nav_entries(st, &nav, mod);
    pstrcats(&nav, "<p><a href=\"index.html\">&larr; Index</a></p>\n", 0);

    st->out = &page;
    page_begin(st, &page, &mod->name, &nav);
    int rc = write_module(st, mod, 1, true);
    if (rc)
        return rc;
    page_end(st, &page);
    nd_printf(&file, "%P.html", &mod->id);
    return nd_format_write(
        st->ctx, st->opts->output, nd_cstr(st->ctx, &file), &page
    );
}

static int write_index_page(struct html_state *st, const pstring_t *title) {
    nd_document *doc = st->links.doc;
    pstring_t page, nav, list;
    if (nd_buf(st->ctx, &page) || nd_buf(st->ctx, &nav)
        || nd_buf(st->ctx, &list))
        return ND_ENOMEM;

    pstrcats(&nav, "<ul>\n<li><a href=\"index.html\">Index</a></li>\n", 0);
    for (size_t m = 0; m < veclen(doc->modules); m++) {
        nd_module *mod = vecptr(doc->modules, m);
        pstring_t link, summary;
        if (nd_buf(st->ctx, &link)
            || nd_format_oneline(st->ctx, &mod->content, &summary))
            return ND_ENOMEM;
        nd_printf(&link, "<li><a href=\"%P.html\">", &mod->id);
        esc(&link, &mod->name);
        pstrcats(&link, "</a>", 0);

        nd_printf(&nav, "%P</li>\n", &link);
        pstrcat(&list, &link);
        if (!nd_empty(&summary)) {
            pstrcats(&list, " &mdash; ", 0);
            esc(&list, &summary);
        }
        pstrcats(&list, "</li>\n", 0);
    }
    pstrcats(&nav, "</ul>\n", 0);

    page_begin(st, &page, title, &nav);
    pstrcats(&page, "<h1>", 0);
    esc(&page, title);
    nd_printf(&page, "</h1>\n<ul>\n%P</ul>\n", &list);
    page_end(st, &page);
    return nd_format_write(st->ctx, st->opts->output, "index.html", &page);
}

static int write_single_page(struct html_state *st, const pstring_t *title) {
    nd_document *doc = st->links.doc;
    size_t modules = veclen(doc->modules);
    pstring_t page, nav;
    if (nd_buf(st->ctx, &page) || nd_buf(st->ctx, &nav))
        return ND_ENOMEM;

    if (modules == 1) {
        nav_entries(st, &nav, vecptr(doc->modules, 0));
    } else {
        pstrcats(&nav, "<ul>\n", 0);
        for (size_t m = 0; m < modules; m++) {
            nd_module *mod = vecptr(doc->modules, m);
            nd_printf(&nav, "<li><a href=\"#%P\">", &mod->id);
            esc(&nav, &mod->name);
            pstrcats(&nav, "</a>", 0);
            nav_entries(st, &nav, mod);
            pstrcats(&nav, "</li>\n", 0);
        }
        pstrcats(&nav, "</ul>\n", 0);
    }

    st->out = &page;
    page_begin(st, &page, title, &nav);
    pstrcats(&page, "<h1>", 0);
    esc(&page, title);
    pstrcats(&page, "</h1>\n", 0);
    for (size_t m = 0; m < modules; m++) {
        int rc = write_module(
            st, vecptr(doc->modules, m), modules == 1 ? 1 : 2, modules > 1
        );
        if (rc)
            return rc;
    }
    page_end(st, &page);
    return nd_format_write(st->ctx, NULL, st->opts->output, &page);
}

int nd_format_html(nd_ctx *ctx, nd_document *doc, const nd_options *opts) {
    struct html_state st = {
        .ctx = ctx,
        .opts = opts,
        .links = { .doc = doc, .extension = "html", .split = opts->split },
    };
    pstring_t title = nd_format_title(doc, opts);
    if (!opts->split)
        return write_single_page(&st, &title);

    for (size_t m = 0; m < veclen(doc->modules); m++) {
        int rc = write_module_page(&st, vecptr(doc->modules, m));
        if (rc)
            return rc;
    }
    return write_index_page(&st, &title);
}
