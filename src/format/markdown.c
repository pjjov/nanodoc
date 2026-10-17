/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "format.h"
#include "transform.h"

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
    nd_document *doc;
    pstring_t *out;
    int level;      /* heading level of groups */
    bool qualified; /* anchors include the module id */
};

static void heading(pstring_t *o, int level, const pstring_t *text, bool code) {
    for (int i = 0; i < level && i < 6; i++)
        pstrcatc(o, '#');
    if (code)
        nd_printf(o, " `%P`\n\n", text);
    else
        nd_printf(o, " %P\n\n", text);
}

static void anchor(
    struct md_state *st, nd_module *mod, nd_entry *e, pstring_t *o
) {
    if (st->qualified)
        nd_printf(o, "%P-%P", &mod->id, &e->id);
    else
        pstrcat(o, &e->id);
}

static void labeled(pstring_t *o, const char *label, const pstring_t *text) {
    if (nd_empty(text))
        return;
    nd_printf(o, "**%s**\n\n%P\n\n", label, text);
}

static int write_entry(
    struct md_state *st, nd_module *mod, nd_entry *e, int level
) {
    pstring_t *o = st->out;
    nd_printf(o, "<a id=\"");
    anchor(st, mod, e, o);
    nd_printf(o, "\"></a>\n\n");
    heading(o, level, &e->name, true);

    if (!nd_empty(&e->prototype))
        nd_printf(o, "```c\n%P\n```\n\n", &e->prototype);

    if (!nd_empty(&e->content)) {
        pstring_t shifted;
        if (nd_format_shift_headings(st->ctx, &e->content, level, &shifted))
            return ND_ENOMEM;
        nd_printf(o, "%P\n\n", &shifted);
    }

    bool any = false;
    for (size_t i = 0; i < veclen(e->params); i++)
        any |= !nd_empty(&vecptr(e->params, i)->description);
    if (any) {
        nd_printf(o, "**Parameters**\n\n");
        for (size_t i = 0; i < veclen(e->params); i++) {
            nd_param_doc *p = vecptr(e->params, i);
            if (nd_empty(&p->description))
                continue;
            nd_printf(o, "- `%P` \xE2\x80\x94 %P\n", &p->name, &p->description);
        }
        pstrcatc(o, '\n');
    }
    labeled(o, "Returns", &e->returns);
    labeled(o, "Errors", &e->errors);
    labeled(o, "Throws", &e->throws);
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

static int write_toc(struct md_state *st, nd_module *mod) {
    pstring_t *o = st->out;
    for (size_t i = 0; i < veclen(mod->entries); i++) {
        nd_entry *e = vecptr(mod->entries, i);
        nd_printf(o, "- [`%P`](#", &e->name);
        anchor(st, mod, e, o);
        pstrcatc(o, ')');
        if (!nd_empty(&e->summary)) {
            pstring_t first;
            nd_format_oneline(st->ctx, &e->summary, &first);
            nd_printf(o, " \xE2\x80\x94 %P", &first);
        }
        pstrcatc(o, '\n');
    }
    pstrcatc(o, '\n');
    return ND_OK;
}

static int write_module(
    struct md_state *st,
    nd_module *mod,
    int level,
    bool heading_wanted,
    bool toc
) {
    pstring_t *o = st->out;
    if (heading_wanted) {
        nd_printf(o, "<a id=\"%P\"></a>\n\n", &mod->id);
        heading(o, level, &mod->name, false);
    }
    if (!nd_empty(&mod->content)) {
        pstring_t shifted;
        if (nd_format_shift_headings(st->ctx, &mod->content, level, &shifted))
            return ND_ENOMEM;
        nd_printf(o, "%P\n\n", &shifted);
    }
    if (toc && veclen(mod->entries) > 1)
        write_toc(st, mod);
    st->level = level + 1;
    return nd_format_each_group(st->ctx, mod, group_cb, st);
}

int nd_format_markdown(nd_ctx *ctx, nd_document *doc, const nd_options *opts) {
    pstring_t out;
    if (nd_buf(ctx, &out))
        return ND_ENOMEM;
    struct md_state st = { ctx, opts, doc, &out, 2, false };
    pstring_t title = nd_format_title(doc, opts);
    size_t modules = veclen(doc->modules);
    int rc;

    if (opts->split) {
        for (size_t m = 0; m < modules; m++) {
            nd_module *mod = vecptr(doc->modules, m);
            pstring_t page;
            if (nd_buf(ctx, &page))
                return ND_ENOMEM;
            st.out = &page;
            nd_format_header(ctx, opts, &page);
            heading(&page, 1, &mod->name, false);
            if ((rc = write_module(&st, mod, 1, false, opts->toc)))
                return rc;
            nd_format_footer(ctx, opts, &page);

            pstring_t name;
            if (nd_buf(ctx, &name))
                return ND_ENOMEM;
            nd_printf(&name, "%P.md", &mod->id);
            if ((rc = nd_format_write(
                     ctx, opts->output, nd_cstr(ctx, &name), &page
                 )))
                return rc;
        }

        nd_format_header(ctx, opts, &out);
        heading(&out, 1, &title, false);
        for (size_t m = 0; m < modules; m++) {
            nd_module *mod = vecptr(doc->modules, m);
            pstring_t summary;
            nd_format_oneline(ctx, &mod->content, &summary);
            nd_printf(&out, "- [%P](%P.md)", &mod->name, &mod->id);
            if (!nd_empty(&summary))
                nd_printf(&out, " \xE2\x80\x94 %P", &summary);
            pstrcatc(&out, '\n');
        }
        pstrcatc(&out, '\n');
        nd_format_footer(ctx, opts, &out);
        return nd_format_write(ctx, opts->output, "index.md", &out);
    }

    st.qualified = modules > 1;
    nd_format_header(ctx, opts, &out);
    heading(&out, 1, &title, false);

    if (modules == 1) {
        nd_module *mod = vecptr(doc->modules, 0);
        if ((rc = write_module(&st, mod, 1, false, opts->toc)))
            return rc;
    } else {
        if (opts->toc) {
            for (size_t m = 0; m < modules; m++) {
                nd_module *mod = vecptr(doc->modules, m);
                nd_printf(&out, "- [%P](#%P)\n", &mod->name, &mod->id);
            }
            pstrcatc(&out, '\n');
        }
        for (size_t m = 0; m < modules; m++) {
            if ((rc = write_module(
                     &st, vecptr(doc->modules, m), 2, true, opts->toc
                 )))
                return rc;
        }
    }
    nd_format_footer(ctx, opts, &out);
    return nd_format_write(ctx, NULL, opts->output, &out);
}
