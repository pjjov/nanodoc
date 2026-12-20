/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "transform.h"

#include "args.h"
#include "extract.h"
#include "parse.h"

#include <cpolyfill/ctype.h>

/* ------------------------------------------------------------------------ */
/* Helpers                                                                   */
/* ------------------------------------------------------------------------ */

pstring_t nd_summary(const pstring_t *content) {
    const char *p = pstrbuf(content);
    size_t n = pstrlen(content);
    size_t i = 0;
    while (i < n) {
        const char *eol = memchr(p + i, '\n', n - i);
        size_t len = eol ? (size_t)(eol - (p + i)) : n - i;
        pstring_t line = nd_slice(p + i, len);
        pstring_t trimmed = nd_trim(&line);
        if (nd_empty(&trimmed) && i > 0)
            break;
        i += len + 1;
    }
    pstring_t para = nd_slice(p, i > n ? n : i);
    return nd_trim(&para);
}

int nd_slugify(nd_ctx *ctx, const pstring_t *name, pstring_t *out) {
    if (nd_buf(ctx, out))
        return ND_ENOMEM;
    const char *p = pstrbuf(name);
    bool dash = false;
    for (size_t i = 0; i < pstrlen(name); i++) {
        unsigned char c = (unsigned char)p[i];
        if (pf_isalnum(c) || c == '_') {
            if (dash && pstrlen(out))
                pstrcatc(out, '-');
            dash = false;
            pstrcatc(out, (char)pf_tolower(c));
        } else {
            dash = true;
        }
    }
    if (nd_empty(out))
        pstrcats(out, "entry", 5);
    return ND_OK;
}

struct idkey {
    pstring_t id;
};

static set_hash_t hash_id(const void *a, void *user) {
    const struct idkey *x = a;
    (void)user;
    return (set_hash_t)iter_hash_bytes(pstrbuf(&x->id), pstrlen(&x->id));
}

static int equal_id(const void *a, const void *b, void *user) {
    const struct idkey *x = a;
    (void)user;
    return pstrequal(&x->id, &((const struct idkey *)b)->id) ? 0 : 1;
}

/* Makes `id` unique within `ids` by appending -2, -3, ... */
static int unique_id(nd_ctx *ctx, set(struct idkey) ids, pstring_t *id) {
    struct idkey key = { *id };
    for (int n = 2; setptr(ids, &key); n++) {
        pstring_t next;
        if (nd_buf(ctx, &next))
            return ND_ENOMEM;
        nd_printf(&next, "%P-%d", id, n);
        key.id = next;
    }
    *id = key.id;
    setadd(ids, &key);
    return ND_OK;
}

static pstring_t path_stem(const char *path) {
    const char *slash = strrchr(path, '/');
    const char *base = slash ? slash + 1 : path;
    const char *dot = strrchr(base, '.');
    return nd_slice(
        base, dot && dot > base ? (size_t)(dot - base) : strlen(base)
    );
}

static long find_group(nd_ctx *ctx, nd_module *mod, const pstring_t *name) {
    for (size_t i = 0; i < veclen(mod->groups); i++) {
        if (pstrequal(&vecptr(mod->groups, i)->name, name))
            return (long)i;
    }
    nd_group g;
    memset(&g, 0, sizeof(g));
    g.name = *name;
    g.entries = vecnew(size_t, ctx->alloc);
    vecpush(mod->groups, &g, 1);
    return (long)veclen(mod->groups) - 1;
}

static const nd_keyword *find_keyword(
    vec(nd_keyword) keywords, enum nd_keyword_id id, size_t *from
) {
    for (size_t i = *from; i < veclen(keywords); i++) {
        const nd_keyword *kw = vecptr(keywords, i);
        if (kw->id == id) {
            *from = i + 1;
            return kw;
        }
    }
    return NULL;
}

/* Joins every occurrence of `id` with a blank line between them. */
static int join_keyword(
    nd_ctx *ctx, vec(nd_keyword) keywords, enum nd_keyword_id id, pstring_t *out
) {
    size_t from = 0;
    const nd_keyword *kw;
    pstring_t acc = { 0 };
    int count = 0;
    while ((kw = find_keyword(keywords, id, &from))) {
        if (count++ == 0) {
            *out = kw->value;
            continue;
        }
        if (count == 2) {
            if (nd_dup(ctx, &acc, out))
                return ND_ENOMEM;
        }
        pstrcats(&acc, "\n\n", 2);
        pstrcat(&acc, &kw->value);
        *out = acc;
    }
    return ND_OK;
}

/* ------------------------------------------------------------------------ */
/* Entries                                                                   */
/* ------------------------------------------------------------------------ */

static int build_params(
    nd_ctx *ctx, nd_loc loc, const nd_comment *c, nd_entry *e
) {
    e->params = vecnew(nd_param_doc, ctx->alloc);
    if (veclen(e->decls) > 0) {
        nd_decl *main = vecptr(e->decls, 0);
        for (size_t i = 0; i < veclen(main->params); i++) {
            nd_param *p = vecptr(main->params, i);
            nd_param_doc doc = { .name = p->name, .type = p->type };
            if (p->variadic && nd_empty(&doc.name))
                doc.name = nd_lit("...");
            vecpush(e->params, &doc, 1);
        }
    }

    size_t from = 0;
    const nd_keyword *kw;
    while ((kw = find_keyword(c->keywords, ND_KW_PARAMETER, &from))) {
        pstring_t v = nd_trim(&kw->value);
        const char *p = pstrbuf(&v);
        size_t n = pstrlen(&v), i = 0;
        while (i < n && !pf_isspace((unsigned char)p[i]))
            i++;
        pstring_t name = nd_slice(p, i);
        /* allow "name: text" / "name - text" */
        if (pstrlen(&name) > 1 && p[i - 1] == ':')
            name = nd_slice(p, i - 1);
        pstring_t desc = nd_slice(p + i, n - i);
        desc = nd_trim(&desc);
        if (pstrlen(&desc) >= 2
            && (desc.buffer[0] == '-' || desc.buffer[0] == ':')
            && desc.buffer[1] == ' ') {
            desc = nd_slice(pstrbuf(&desc) + 2, pstrlen(&desc) - 2);
            desc = nd_trim(&desc);
        }

        bool found = false;
        for (size_t j = 0; j < veclen(e->params); j++) {
            nd_param_doc *pd = vecptr(e->params, j);
            if (pstrequal(&pd->name, &name)) {
                pd->description = desc;
                found = true;
                break;
            }
        }
        if (!found) {
            nd_warn(
                ctx,
                kw->loc,
                "documented parameter '%.*s' does not exist in '%.*s'",
                (int)pstrlen(&name),
                pstrbuf(&name),
                (int)pstrlen(&e->name),
                pstrbuf(&e->name)
            );
            nd_param_doc doc = { .name = name, .description = desc };
            vecpush(e->params, &doc, 1);
        }
    }
    (void)loc;
    return ND_OK;
}

static int build_entry(
    nd_ctx *ctx,
    nd_module *mod,
    set(struct idkey) ids,
    const nd_comment *c,
    long group
) {
    nd_entry e;
    memset(&e, 0, sizeof(e));
    e.loc = c->loc;
    e.group = group;
    e.decls = vecnew(nd_decl, ctx->alloc);

    const pstring_t *source = NULL;
    if (!nd_empty(&c->prototype))
        source = &c->prototype;
    else if (!nd_empty(&c->decl_block))
        source = &c->decl_block;

    if (source) {
        /* a custom prototype describes a single declaration (or variants) */
        nd_settings settings = c->settings;
        int rc = nd_parse_block(ctx, c->loc, source, &settings, e.decls);
        if (rc < 0)
            return rc;
    }

    size_t from = 0;
    const nd_keyword *name_kw = find_keyword(c->keywords, ND_KW_NAME, &from);

    if (veclen(e.decls) > 0) {
        nd_decl *main = vecptr(e.decls, 0);
        e.kind = main->kind;
        e.name = main->name;
    }
    if (name_kw && !nd_empty(&name_kw->value))
        e.name = name_kw->value;

    if (nd_empty(&e.name)) {
        if (nd_empty(&c->content) && !source)
            return ND_OK;
        nd_warn(
            ctx,
            c->loc,
            "documentation comment has no usable declaration; "
            "skipping (use Name: to document it anyway)"
        );
        return ND_OK;
    }

    e.content = c->content;
    e.summary = nd_summary(&c->content);
    join_keyword(ctx, c->keywords, ND_KW_RETURNS, &e.returns);
    join_keyword(ctx, c->keywords, ND_KW_ERRORS, &e.errors);
    join_keyword(ctx, c->keywords, ND_KW_THROWS, &e.throws);
    build_params(ctx, c->loc, c, &e);

    if (!nd_empty(&e.returns) && veclen(e.decls) > 0) {
        nd_decl *main = vecptr(e.decls, 0);
        if (main->kind == ND_DECL_FUNCTION && nd_eq(&main->return_type, "void"))
            nd_warn(
                ctx,
                c->loc,
                "'%.*s' returns void but has a Returns description",
                (int)pstrlen(&e.name),
                pstrbuf(&e.name)
            );
    }

    if (!nd_empty(&c->prototype)) {
        e.prototype = c->prototype;
    } else if (veclen(e.decls) > 0) {
        pstring_t proto;
        if (nd_buf(ctx, &proto))
            return ND_ENOMEM;
        for (size_t i = 0; i < veclen(e.decls); i++) {
            if (i)
                pstrcatc(&proto, '\n');
            pstrcat(&proto, &vecptr(e.decls, i)->text);
        }
        e.prototype = proto;
    }

    if (nd_slugify(ctx, &e.name, &e.id) || unique_id(ctx, ids, &e.id))
        return ND_ENOMEM;

    vecpush(mod->entries, &e, 1);
    if (group >= 0) {
        size_t index = veclen(mod->entries) - 1;
        vecpush(vecptr(mod->groups, (size_t)group)->entries, &index, 1);
    }
    return ND_OK;
}

int nd_transform_comments(
    nd_ctx *ctx, const char *path, vec(nd_comment) comments, nd_module *out
) {
    memset(out, 0, sizeof(*out));
    out->path = nd_lit(path);
    out->name = path_stem(path);
    out->entries = vecnew(nd_entry, ctx->alloc);
    out->groups = vecnew(nd_group, ctx->alloc);
    pstring_t stem = path_stem(path);
    if (nd_slugify(ctx, &stem, &out->id))
        return ND_ENOMEM;

    set(struct idkey) ids = setnew(struct idkey, hash_id, equal_id, ctx->alloc);
    long group = -1;
    bool have_module = false;

    for (size_t i = 0; i < veclen(comments); i++) {
        nd_comment *c = vecptr(comments, i);

        size_t from = 0;
        const nd_keyword *kw;
        bool module_comment = false;
        for (enum nd_keyword_id id = ND_KW_MODULE; id <= ND_KW_TITLE; id++) {
            from = 0;
            if ((kw = find_keyword(c->keywords, id, &from))) {
                module_comment = true;
                if (!nd_empty(&kw->value))
                    out->name = kw->value;
            }
        }
        if (module_comment) {
            if (have_module)
                nd_warn(
                    ctx, c->loc, "file already has a Module/File/Title comment"
                );
            have_module = true;
            out->content = c->content;
            continue;
        }

        from = 0;
        while ((kw = find_keyword(c->keywords, ND_KW_GROUP, &from))) {
            pstring_t name = nd_trim(&kw->value);
            group = nd_empty(&name) ? -1 : find_group(ctx, out, &name);
        }

        if (nd_empty(&c->content) && nd_empty(&c->decl_block)
            && nd_empty(&c->prototype))
            continue;

        int rc = build_entry(ctx, out, ids, c, group);
        if (rc)
            return rc;
    }
    return ND_OK;
}

int nd_transform_file(nd_ctx *ctx, const char *path, nd_document *doc) {
    pstring_t source;
    int rc = nd_extract_read(ctx, path, &source);
    if (rc)
        return rc;

    nd_settings settings;
    if (nd_settings_init(ctx, &settings))
        return ND_ENOMEM;
    if (ctx->opts && ctx->opts->keywords_file) {
        rc = nd_extract_load_keywords(ctx, ctx->opts->keywords_file, &settings);
        if (rc)
            return rc;
    }

    vec(nd_comment) comments = vecnew(nd_comment, ctx->alloc);
    rc = nd_extract_comments(ctx, path, &source, &settings, comments);
    if (rc)
        return rc;

    nd_module mod;
    rc = nd_transform_comments(ctx, path, comments, &mod);
    if (rc)
        return rc;

    if (!doc->modules)
        doc->modules = vecnew(nd_module, ctx->alloc);

    /* Different directories can hold equally named headers. */
    for (int n = 2;; n++) {
        bool taken = false;
        for (size_t i = 0; i < veclen(doc->modules); i++)
            taken |= pstrequal(&vecptr(doc->modules, i)->id, &mod.id) != 0;
        if (!taken)
            break;
        pstring_t next;
        if (nd_buf(ctx, &next))
            return ND_ENOMEM;
        nd_printf(&next, "%P-%d", &mod.id, n);
        mod.id = next;
    }
    vecpush(doc->modules, &mod, 1);
    return ND_OK;
}
