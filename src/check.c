/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "check.h"

#include "parse.h"
#include "scan.h"

/* Steps over `extern "C" {` and stray closing braces, which would otherwise
   hide the declarations after them. */
static const char *skip_linkage(const char *p, const char *end) {
    for (;;) {
        p = nd_parse_skip_blank(p, end);
        if (p < end && *p == '}') {
            p++;
            continue;
        }
        if (end - p < 6 || memcmp(p, "extern", 6) != 0)
            return p;
        const char *q = nd_parse_skip_blank(p + 6, end);
        if (q >= end || *q != '"')
            return p;
        q = nd_parse_skip_blank(nd_skip_literal(q, end), end);
        if (q >= end || *q != '{')
            return p;
        p = q + 1;
    }
}

static bool needs_documentation(const nd_decl *d) {
    const char *name = pstrbuf(&d->name);
    if (nd_empty(&d->name) || name[0] == '_'
        || nd_eq(&d->name, "static_assert"))
        return false;
    switch (d->kind) {
    case ND_DECL_MACRO:
        return name + pstrlen(&d->name) < pstrbuf(&d->text) + pstrlen(&d->text);
    case ND_DECL_STRUCT:
    case ND_DECL_UNION:
    case ND_DECL_ENUM:
        return veclen(d->members) > 0;
    default:
        return true;
    }
}

int nd_check_undocumented(
    nd_ctx *ctx,
    const char *path,
    const pstring_t *source,
    const nd_settings *settings,
    vec(pstring_t) gaps,
    nd_module *mod
) {
    set(pstring_t) known = setnew(pstring_t, nd_hash, nd_equal, ctx->alloc);
    if (!known)
        return ND_ENOMEM;
    for (size_t i = 0; i < veclen(mod->entries); i++) {
        nd_entry *e = vecptr(mod->entries, i);
        setadd(known, &e->name);
        for (size_t d = 0; d < veclen(e->decls); d++)
            setadd(known, &vecptr(e->decls, d)->name);
    }

    /* expanding to generic types is not a reason to skip a declaration */
    nd_settings lenient = *settings;
    lenient.macro_generics = true;

    const char *counted = pstrbuf(source);
    nd_loc loc = { path, 1 };
    for (size_t i = 0; i < veclen(gaps); i++) {
        const pstring_t *gap = vecptr(gaps, i);
        const char *p = pstrbuf(gap);
        const char *end = p + pstrlen(gap);
        pstring_t statement;

        while (p = skip_linkage(p, end), nd_parse_next(&p, end, &statement)) {
            const char *start = pstrbuf(&statement);
            if (*start == '#' && !nd_parse_is_define(&statement))
                continue;
            for (; counted < start; counted++)
                loc.line += *counted == '\n';

            nd_decl d;
            ctx->muted = true;
            int rc = nd_parse_decl(ctx, loc, &statement, &lenient, &d);
            ctx->muted = false;
            if (rc == ND_ENOMEM)
                return rc;
            if (rc || !needs_documentation(&d) || setptr(known, &d.name))
                continue;
            setadd(known, &d.name);
            nd_warn(
                ctx,
                loc,
                "'%.*s' is not documented",
                (int)pstrlen(&d.name),
                pstrbuf(&d.name)
            );
        }
    }
    return ND_OK;
}
