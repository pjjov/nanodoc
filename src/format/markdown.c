/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "format.h"
#include "scan.h"

/* Layout of one entry:

       <a id="anchor"></a>
       ### `name`
       ```c
       prototype
       ```
       content (headings shifted below the entry heading)
       **Parameters** / **Returns** / **Errors** / **Throws**

   Single file: header, title, TOC, modules (only when there are several),
   groups, entries, footer. Split: one file per module plus index.md. */

struct md_state {
    nd_ctx *ctx;
    const nd_options *opts;
    nd_links links;
    pstring_t *out;
    int level; /* heading level of groups */
};

static void heading(pstring_t *o, int level, const pstring_t *text, bool code) {
    for (int i = 0; i < level && i < 6; i++)
        pstrcatc(o, '#');
    if (code)
        nd_printf(o, " `%P`\n\n", text);
    else
        nd_printf(o, " %P\n\n", text);
}

/* Copies one line, turning code spans that name an entry into links. Spans
   inside of a link text are left alone. */
static void link_line(
    struct md_state *st, const char *p, const char *end, pstring_t *out
) {
    int brackets = 0;
    while (p < end) {
        if (*p == '\\' && p + 1 < end) {
            nd_cat(out, p, 2);
            p += 2;
            continue;
        }
        if (*p != '`') {
            brackets += (*p == '[') - (*p == ']');
            pstrcatc(out, *p++);
            continue;
        }

        size_t ticks = 0;
        while (p + ticks < end && p[ticks] == '`')
            ticks++;
        const char *close = p + ticks;
        size_t run = 0;
        while (close < end) { /* a run of exactly as many backticks */
            for (run = 0; close + run < end && close[run] == '`';)
                run++;
            if (run == ticks)
                break;
            close += run ? run : 1;
        }
        if (close >= end) {
            nd_cat(out, p, ticks);
            p += ticks;
            continue;
        }

        pstring_t code = nd_slice(p + ticks, (size_t)(close - p) - ticks);
        pstring_t href;
        size_t whole = (size_t)(close - p) + ticks;
        if (nd_buf(st->ctx, &href))
            return;
        if (brackets <= 0 && nd_format_href(&st->links, &code, &href)) {
            pstrcatc(out, '[');
            nd_cat(out, p, whole);
            nd_printf(out, "](%P)", &href);
        } else {
            nd_cat(out, p, whole);
        }
        p += whole;
    }
}

/* Links code spans. Lines indented like a code block are copied as they are,
   even though they could also belong to a list. */
static int link_code(
    struct md_state *st, const pstring_t *markdown, pstring_t *out
) {
    const char *p = pstrbuf(markdown);
    const char *end = p + pstrlen(markdown);
    nd_fence fence = { 0 };
    if (nd_buf(st->ctx, out))
        return ND_ENOMEM;
    for (;;) {
        const char *eol = nd_line_end(p, end);
        size_t len = (size_t)(eol - p);
        bool code = nd_fence_line(&fence, p, len) || (len && *p == '\t')
            || (len >= 4 && memcmp(p, "    ", 4) == 0);
        if (code)
            nd_cat(out, p, len);
        else
            link_line(st, p, eol, out);
        if (eol == end)
            return ND_OK;
        pstrcatc(out, '\n');
        p = eol + 1;
    }
}

/* Writes a block of comment text, with its headings below `level`. */
static int write_text(struct md_state *st, const pstring_t *text, int level) {
    pstring_t linked, shifted;
    if (nd_empty(text))
        return ND_OK;
    if (link_code(st, text, &linked)
        || nd_format_shift_headings(st->ctx, &linked, level, &shifted))
        return ND_ENOMEM;
    nd_printf(st->out, "%P\n\n", &shifted);
    return ND_OK;
}

static int labeled(
    struct md_state *st, const char *label, const pstring_t *text
) {
    if (nd_empty(text))
        return ND_OK;
    nd_printf(st->out, "**%s**\n\n", label);
    return write_text(st, text, 0);
}

static int definitions(
    struct md_state *st, const char *label, vec(nd_param_doc) items
) {
    pstring_t *o = st->out;
    if (!nd_format_any_described(items))
        return ND_OK;
    nd_printf(o, "**%s**\n\n", label);
    for (size_t i = 0; i < veclen(items); i++) {
        nd_param_doc *p = vecptr(items, i);
        pstring_t text;
        if (nd_empty(&p->description))
            continue;
        if (link_code(st, &p->description, &text))
            return ND_ENOMEM;
        nd_printf(o, "- `%P` \xE2\x80\x94 ", &p->name);
        /* further lines are indented to stay in the list item */
        const char *s = pstrbuf(&text);
        for (size_t c = 0; c < pstrlen(&text); c++) {
            pstrcatc(o, s[c]);
            if (s[c] == '\n' && c + 1 < pstrlen(&text) && s[c + 1] != '\n')
                pstrcats(o, "  ", 2);
        }
        pstrcatc(o, '\n');
    }
    pstrcatc(o, '\n');
    return ND_OK;
}

static int write_entry(
    struct md_state *st, nd_module *mod, nd_entry *e, int level
) {
    pstring_t *o = st->out;
    int rc;
    st->links.entry = e;
    pstrcats(o, "<a id=\"", 0);
    nd_format_anchor(&st->links, mod, e, o);
    pstrcats(o, "\"></a>\n\n", 0);
    heading(o, level, &e->name, true);

    if (!nd_empty(&e->prototype))
        nd_printf(o, "```c\n%P\n```\n\n", &e->prototype);

    if ((rc = labeled(st, "Deprecated", &e->deprecated))
        || (rc = write_text(st, &e->content, level))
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
    struct md_state *st = user;
    int entry_level = st->level + 1;
    if (!nd_empty(group)) {
        heading(st->out, st->level, group, false);
    } else {
        entry_level = st->level; /* ungrouped entries sit at group level */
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

static void write_toc(struct md_state *st, nd_module *mod) {
    pstring_t *o = st->out;
    for (size_t i = 0; i < veclen(mod->entries); i++) {
        nd_entry *e = vecptr(mod->entries, i);
        nd_printf(o, "- [`%P`](#", &e->name);
        nd_format_anchor(&st->links, mod, e, o);
        pstrcatc(o, ')');
        if (!nd_empty(&e->summary)) {
            pstring_t first;
            nd_format_oneline(st->ctx, &e->summary, &first);
            nd_printf(o, " \xE2\x80\x94 %P", &first);
        }
        pstrcatc(o, '\n');
    }
    pstrcatc(o, '\n');
}

static int write_module(
    struct md_state *st, nd_module *mod, int level, bool heading_wanted
) {
    pstring_t *o = st->out;
    st->links.module = mod;
    if (heading_wanted) {
        nd_printf(o, "<a id=\"%P\"></a>\n\n", &mod->id);
        heading(o, level, &mod->name, false);
    }
    int rc = write_text(st, &mod->content, level);
    if (rc)
        return rc;
    if (st->opts->toc && veclen(mod->entries) > 1)
        write_toc(st, mod);
    st->level = level + 1;
    return nd_format_each_group(st->ctx, mod, group_cb, st);
}

static int write_module_file(struct md_state *st, nd_module *mod) {
    pstring_t page, name;
    if (nd_buf(st->ctx, &page) || nd_buf(st->ctx, &name))
        return ND_ENOMEM;
    st->out = &page;
    nd_format_header(st->ctx, st->opts, &page);
    heading(&page, 1, &mod->name, false);
    int rc = write_module(st, mod, 1, false);
    if (rc)
        return rc;
    nd_format_footer(st->ctx, st->opts, &page);
    nd_printf(&name, "%P.md", &mod->id);
    return nd_format_write(
        st->ctx, st->opts->output, nd_cstr(st->ctx, &name), &page
    );
}

static int write_index_file(struct md_state *st, const pstring_t *title) {
    nd_document *doc = st->links.doc;
    pstring_t out;
    if (nd_buf(st->ctx, &out))
        return ND_ENOMEM;
    nd_format_header(st->ctx, st->opts, &out);
    heading(&out, 1, title, false);
    for (size_t m = 0; m < veclen(doc->modules); m++) {
        nd_module *mod = vecptr(doc->modules, m);
        pstring_t summary;
        if (nd_format_oneline(st->ctx, &mod->content, &summary))
            return ND_ENOMEM;
        nd_printf(&out, "- [%P](%P.md)", &mod->name, &mod->id);
        if (!nd_empty(&summary))
            nd_printf(&out, " \xE2\x80\x94 %P", &summary);
        pstrcatc(&out, '\n');
    }
    pstrcatc(&out, '\n');
    nd_format_footer(st->ctx, st->opts, &out);
    return nd_format_write(st->ctx, st->opts->output, "index.md", &out);
}

static int write_single_file(struct md_state *st, const pstring_t *title) {
    nd_document *doc = st->links.doc;
    size_t modules = veclen(doc->modules);
    pstring_t out;
    if (nd_buf(st->ctx, &out))
        return ND_ENOMEM;
    st->out = &out;
    nd_format_header(st->ctx, st->opts, &out);
    heading(&out, 1, title, false);
    if (modules > 1 && st->opts->toc) {
        for (size_t m = 0; m < modules; m++) {
            nd_module *mod = vecptr(doc->modules, m);
            nd_printf(&out, "- [%P](#%P)\n", &mod->name, &mod->id);
        }
        pstrcatc(&out, '\n');
    }
    for (size_t m = 0; m < modules; m++) {
        int rc = write_module(
            st, vecptr(doc->modules, m), modules == 1 ? 1 : 2, modules > 1
        );
        if (rc)
            return rc;
    }
    nd_format_footer(st->ctx, st->opts, &out);
    return nd_format_write(st->ctx, NULL, st->opts->output, &out);
}

int nd_format_markdown(nd_ctx *ctx, nd_document *doc, const nd_options *opts) {
    struct md_state st = {
        .ctx = ctx,
        .opts = opts,
        .links = { .doc = doc, .extension = "md", .split = opts->split },
    };
    pstring_t title = nd_format_title(doc, opts);
    if (!opts->split)
        return write_single_file(&st, &title);

    for (size_t m = 0; m < veclen(doc->modules); m++) {
        int rc = write_module_file(&st, vecptr(doc->modules, m));
        if (rc)
            return rc;
    }
    return write_index_file(&st, &title);
}
