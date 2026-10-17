/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "format.h"
#include "md.h"
#include "transform.h"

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
      "@media(max-width:50rem){.layout{display:block}nav.toc{position:static;"
      "max-height:none}}";

struct html_state {
    nd_ctx *ctx;
    const nd_options *opts;
    nd_document *doc;
    pstring_t *out;
    int level;
    bool qualified;
    bool split;
};

/* ---- Markdown rendering ------------------------------------------------ */

struct render {
    pstring_t *out;
    bool ordered[32];
    int depth;
};

static void esc(pstring_t *o, const pstring_t *s) {
    if (nd_empty(s))
        return;
    pstrenc(o, s, "html");
}

static void r_enter_block(
    void *u, enum nd_md_block t, int arg, const pstring_t *text
) {
    struct render *r = u;
    pstring_t *o = r->out;
    switch (t) {
    case ND_MD_PARAGRAPH:
        pstrcats(o, "<p>", 3);
        break;
    case ND_MD_HEADING:
        nd_printf(o, "<h%d>", arg);
        break;
    case ND_MD_CODE:
        if (text && !nd_empty(text)) {
            pstrcats(o, "<pre><code class=\"language-", 0);
            esc(o, text);
            pstrcats(o, "\">", 2);
        } else {
            pstrcats(o, "<pre><code>", 0);
        }
        break;
    case ND_MD_LIST:
        if (r->depth < 32)
            r->ordered[r->depth] = arg != 0;
        r->depth++;
        if (arg > 1)
            nd_printf(o, "<ol start=\"%d\">\n", arg);
        else
            pstrcats(o, arg ? "<ol>\n" : "<ul>\n", 0);
        break;
    case ND_MD_ITEM:
        pstrcats(o, "<li>", 4);
        break;
    case ND_MD_QUOTE:
        pstrcats(o, "<blockquote>\n", 0);
        break;
    case ND_MD_RULE:
        pstrcats(o, "<hr>\n", 0);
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
        pstrcats(o, "</h>\n", 0);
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
    }
}

static void r_enter_span(void *u, enum nd_md_span t, const pstring_t *text) {
    struct render *r = u;
    pstring_t *o = r->out;
    switch (t) {
    case ND_MD_CODESPAN:
        pstrcats(o, "<code>", 0);
        break;
    case ND_MD_EM:
        pstrcats(o, "<em>", 0);
        break;
    case ND_MD_STRONG:
        pstrcats(o, "<strong>", 0);
        break;
    case ND_MD_LINK:
        pstrcats(o, "<a href=\"", 0);
        esc(o, text);
        pstrcats(o, "\">", 2);
        break;
    case ND_MD_IMAGE:
        pstrcats(o, "<img src=\"", 0);
        esc(o, text);
        pstrcats(o, "\" alt=\"", 0);
        break;
    }
}

static void r_leave_span(void *u, enum nd_md_span t) {
    struct render *r = u;
    pstring_t *o = r->out;
    switch (t) {
    case ND_MD_CODESPAN:
        pstrcats(o, "</code>", 0);
        break;
    case ND_MD_EM:
        pstrcats(o, "</em>", 0);
        break;
    case ND_MD_STRONG:
        pstrcats(o, "</strong>", 0);
        break;
    case ND_MD_LINK:
        pstrcats(o, "</a>", 0);
        break;
    case ND_MD_IMAGE:
        pstrcats(o, "\">", 2);
        break;
    }
}

static void r_text(void *u, const pstring_t *s) {
    esc(((struct render *)u)->out, s);
}
static void r_br(void *u) { pstrcats(((struct render *)u)->out, "<br>\n", 0); }
static void r_soft(void *u) { pstrcatc(((struct render *)u)->out, '\n'); }
static void r_raw(void *u, const pstring_t *s) {
    pstrcat(((struct render *)u)->out, s);
}

static const nd_md_vt html_vt = {
    r_enter_block, r_leave_block, r_enter_span, r_leave_span,
    r_text,        r_br,          r_soft,       r_raw,
};

/* Heading close tags need the level: patch "</h>" after the fact. */
static int render_md(
    nd_ctx *ctx, const pstring_t *md, int offset, pstring_t *out
) {
    if (nd_empty(md))
        return ND_OK;
    pstring_t tmp;
    if (nd_buf(ctx, &tmp))
        return ND_ENOMEM;
    struct render r = { &tmp, { false }, 0 };
    int rc = nd_md_walk(ctx, md, offset, &html_vt, &r);
    if (rc)
        return rc;

    /* Replace </h> with the matching </hN> by re-reading the opening tags. */
    const char *p = pstrbuf(&tmp);
    const char *end = p + pstrlen(&tmp);
    int level = 1;
    while (p < end) {
        if (p[0] == '<' && p + 3 < end && p[1] == 'h' && p[2] >= '1'
            && p[2] <= '6' && p[3] == '>') {
            level = p[2] - '0';
            pstrcats(out, p, 4);
            p += 4;
        } else if (p + 4 <= end && memcmp(p, "</h>", 4) == 0) {
            nd_printf(out, "</h%d>", level);
            p += 4;
        } else {
            pstrcatc(out, *p++);
        }
    }
    return ND_OK;
}

/* ---- Page pieces ----------------------------------------------------- */

static int page_begin(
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
    if (nav && !nd_empty(nav))
        nd_printf(o, "<nav class=\"toc\">\n%P</nav>\n", nav);
    pstrcats(o, "<main>\n", 0);
    return ND_OK;
}

static void page_end(struct html_state *st, pstring_t *o) {
    pstrcats(o, "</main>\n</div>\n", 0);
    nd_format_footer(st->ctx, st->opts, o);
    pstrcats(o, "</body>\n</html>\n", 0);
}

static void anchor(
    struct html_state *st, nd_module *mod, nd_entry *e, pstring_t *o
) {
    if (st->qualified)
        nd_printf(o, "%P-%P", &mod->id, &e->id);
    else
        pstrcat(o, &e->id);
}

static const char *kind_label(enum nd_decl_kind k) {
    switch (k) {
    case ND_DECL_FUNCTION:
        return "function";
    case ND_DECL_MACRO:
        return "macro";
    case ND_DECL_MACRO_FUNC:
        return "macro";
    case ND_DECL_STRUCT:
        return "struct";
    case ND_DECL_UNION:
        return "union";
    case ND_DECL_ENUM:
        return "enum";
    case ND_DECL_TYPEDEF:
        return "typedef";
    case ND_DECL_VARIABLE:
        return "variable";
    default:
        return "";
    }
}

static int labeled(
    struct html_state *st, const char *label, const pstring_t *text
) {
    if (nd_empty(text))
        return ND_OK;
    nd_printf(st->out, "<div class=\"label\">%s</div>\n", label);
    return render_md(st->ctx, text, 0, st->out);
}

static int write_entry(
    struct html_state *st, nd_module *mod, nd_entry *e, int level
) {
    pstring_t *o = st->out;
    int rc;
    pstrcats(o, "<section class=\"entry\" id=\"", 0);
    anchor(st, mod, e, o);
    nd_printf(
        o, "\">\n<h%d><a class=\"anchor\" href=\"#", level > 6 ? 6 : level
    );
    anchor(st, mod, e, o);
    pstrcats(o, "\"><code>", 0);
    esc(o, &e->name);
    nd_printf(
        o,
        "</code></a><span class=\"kind\">%s</span></h%d>\n",
        kind_label(e->kind),
        level > 6 ? 6 : level
    );

    if (!nd_empty(&e->prototype)) {
        pstrcats(o, "<pre class=\"prototype\"><code>", 0);
        esc(o, &e->prototype);
        pstrcats(o, "</code></pre>\n", 0);
    }
    if ((rc = render_md(st->ctx, &e->content, level, o)))
        return rc;

    bool any = false;
    for (size_t i = 0; i < veclen(e->params); i++)
        any |= !nd_empty(&vecptr(e->params, i)->description);
    if (any) {
        pstrcats(
            o,
            "<div class=\"label\">Parameters</div>\n<dl class=\"params\">\n",
            0
        );
        for (size_t i = 0; i < veclen(e->params); i++) {
            nd_param_doc *p = vecptr(e->params, i);
            if (nd_empty(&p->description))
                continue;
            pstrcats(o, "<dt><code>", 0);
            esc(o, &p->name);
            pstrcats(o, "</code></dt>\n<dd>", 0);
            if ((rc = render_md(st->ctx, &p->description, 0, o)))
                return rc;
            pstrcats(o, "</dd>\n", 0);
        }
        pstrcats(o, "</dl>\n", 0);
    }
    if ((rc = labeled(st, "Returns", &e->returns))
        || (rc = labeled(st, "Errors", &e->errors))
        || (rc = labeled(st, "Throws", &e->throws)))
        return rc;
    pstrcats(o, "</section>\n", 0);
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
    if (heading) {
        nd_printf(o, "<h%d id=\"%P\">", level, &mod->id);
        esc(o, &mod->name);
        nd_printf(o, "</h%d>\n", level);
    }
    int rc = render_md(st->ctx, &mod->content, level, o);
    if (rc)
        return rc;
    st->level = level + 1;
    return nd_format_each_group(st->ctx, mod, group_cb, st);
}

/* Sidebar: entries of `mod`; links get `page` prepended (split mode). */
static void nav_entries(
    struct html_state *st, pstring_t *nav, nd_module *mod, const char *page
) {
    for (size_t i = 0; i < veclen(mod->entries); i++) {
        nd_entry *e = vecptr(mod->entries, i);
        nd_printf(nav, "<li><a href=\"%s#", page);
        anchor(st, mod, e, nav);
        pstrcats(nav, "\"><code>", 0);
        esc(nav, &e->name);
        pstrcats(nav, "</code></a></li>\n", 0);
    }
}

/* Sidebar items for `mod`; links get `page` prepended (split mode). */
static void nav_module(
    struct html_state *st,
    pstring_t *nav,
    nd_module *mod,
    const char *page,
    bool with_name
) {
    if (!with_name) {
        if (st->opts->toc)
            nav_entries(st, nav, mod, page);
        return;
    }
    nd_printf(nav, "<li><a href=\"%s#%P\">", page, &mod->id);
    esc(nav, &mod->name);
    pstrcats(nav, "</a>", 0);
    if (st->opts->toc && veclen(mod->entries)) {
        pstrcats(nav, "<ul>\n", 0);
        nav_entries(st, nav, mod, page);
        pstrcats(nav, "</ul>", 0);
    }
    pstrcats(nav, "</li>\n", 0);
}

int nd_format_html(nd_ctx *ctx, nd_document *doc, const nd_options *opts) {
    struct html_state st = { ctx, opts, doc, NULL, 2, false, opts->split };
    pstring_t title = nd_format_title(doc, opts);
    size_t modules = veclen(doc->modules);
    int rc;

    if (opts->split) {
        pstring_t index_nav;
        if (nd_buf(ctx, &index_nav))
            return ND_ENOMEM;
        pstrcats(
            &index_nav, "<ul>\n<li><a href=\"index.html\">Index</a></li>\n", 0
        );
        for (size_t m = 0; m < modules; m++) {
            nd_module *mod = vecptr(doc->modules, m);
            nd_printf(&index_nav, "<li><a href=\"%P.html\">", &mod->id);
            esc(&index_nav, &mod->name);
            pstrcats(&index_nav, "</a></li>\n", 0);
        }
        pstrcats(&index_nav, "</ul>\n", 0);

        for (size_t m = 0; m < modules; m++) {
            nd_module *mod = vecptr(doc->modules, m);
            pstring_t page, nav, file;
            if (nd_buf(ctx, &page) || nd_buf(ctx, &nav) || nd_buf(ctx, &file))
                return ND_ENOMEM;
            pstrcats(&nav, "<ul>\n", 0);
            nav_module(&st, &nav, mod, "", false);
            pstrcats(
                &nav,
                "</ul>\n<p><a href=\"index.html\">&larr; Index</a></p>\n",
                0
            );
            st.out = &page;
            page_begin(&st, &page, &mod->name, &nav);
            if ((rc = write_module(&st, mod, 1, true)))
                return rc;
            page_end(&st, &page);
            nd_printf(&file, "%P.html", &mod->id);
            if ((rc = nd_format_write(
                     ctx, opts->output, nd_cstr(ctx, &file), &page
                 )))
                return rc;
        }

        pstring_t page;
        if (nd_buf(ctx, &page))
            return ND_ENOMEM;
        st.out = &page;
        page_begin(&st, &page, &title, &index_nav);
        pstrcats(&page, "<h1>", 0);
        esc(&page, &title);
        pstrcats(&page, "</h1>\n<ul>\n", 0);
        for (size_t m = 0; m < modules; m++) {
            nd_module *mod = vecptr(doc->modules, m);
            pstring_t summary;
            nd_format_oneline(ctx, &mod->content, &summary);
            nd_printf(&page, "<li><a href=\"%P.html\">", &mod->id);
            esc(&page, &mod->name);
            pstrcats(&page, "</a>", 0);
            if (!nd_empty(&summary)) {
                pstrcats(&page, " &mdash; ", 0);
                esc(&page, &summary);
            }
            pstrcats(&page, "</li>\n", 0);
        }
        pstrcats(&page, "</ul>\n", 0);
        page_end(&st, &page);
        return nd_format_write(ctx, opts->output, "index.html", &page);
    }

    pstring_t page, nav;
    if (nd_buf(ctx, &page) || nd_buf(ctx, &nav))
        return ND_ENOMEM;
    st.out = &page;
    st.qualified = modules > 1;

    pstrcats(&nav, "<ul>\n", 0);
    for (size_t m = 0; m < modules; m++)
        nav_module(&st, &nav, vecptr(doc->modules, m), "", modules > 1);
    pstrcats(&nav, "</ul>\n", 0);

    page_begin(&st, &page, &title, &nav);
    pstrcats(&page, "<h1>", 0);
    esc(&page, &title);
    pstrcats(&page, "</h1>\n", 0);
    for (size_t m = 0; m < modules; m++) {
        nd_module *mod = vecptr(doc->modules, m);
        rc = modules == 1 ? write_module(&st, mod, 1, false)
                          : write_module(&st, mod, 2, true);
        if (rc)
            return rc;
    }
    page_end(&st, &page);
    return nd_format_write(ctx, NULL, opts->output, &page);
}
