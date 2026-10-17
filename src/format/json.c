/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "format.h"

static void indent(pstring_t *o, int n) {
    for (int i = 0; i < n; i++)
        pstrcats(o, "  ", 2);
}

static void str(pstring_t *o, const pstring_t *s) {
    pstrcatc(o, '"');
    if (s && pstrlen(s))
        pstrenc_json(o, s);
    pstrcatc(o, '"');
}

/* depth < 0 writes the member inline. */
static void key(pstring_t *o, int depth, const char *name, bool *first) {
    if (!*first)
        pstrcats(o, depth < 0 ? ", " : ",\n", 0);
    *first = false;
    if (depth >= 0)
        indent(o, depth);
    nd_printf(o, "\"%s\": ", name);
}

static void kstr(
    pstring_t *o, int d, const char *name, const pstring_t *s, bool *first
) {
    key(o, d, name, first);
    str(o, s);
}

static const char *kind_name(enum nd_decl_kind k) {
    switch (k) {
    case ND_DECL_FUNCTION:
        return "function";
    case ND_DECL_MACRO:
        return "macro";
    case ND_DECL_MACRO_FUNC:
        return "macro-function";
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
        return "unknown";
    }
}

static void decl_json(pstring_t *o, int d, nd_decl *decl) {
    bool first = true;
    pstrcats(o, "{\n", 2);
    key(o, d + 1, "kind", &first);
    nd_printf(o, "\"%s\"", kind_name(decl->kind));
    kstr(o, d + 1, "name", &decl->name, &first);
    kstr(o, d + 1, "text", &decl->text, &first);
    kstr(o, d + 1, "return_type", &decl->return_type, &first);
    kstr(o, d + 1, "target", &decl->target, &first);

    key(o, d + 1, "params", &first);
    pstrcatc(o, '[');
    for (size_t i = 0; i < veclen(decl->params); i++) {
        nd_param *p = vecptr(decl->params, i);
        bool f = true;
        pstrcats(o, i ? ", {" : "{", 0);
        kstr(o, -1, "name", &p->name, &f);
        kstr(o, -1, "type", &p->type, &f);
        key(o, -1, "variadic", &f);
        pstrcats(o, p->variadic ? "true" : "false", 0);
        pstrcatc(o, '}');
    }
    pstrcatc(o, ']');

    key(o, d + 1, "members", &first);
    pstrcatc(o, '[');
    for (size_t i = 0; i < veclen(decl->members); i++) {
        nd_member *m = vecptr(decl->members, i);
        bool f = true;
        pstrcats(o, i ? ", {" : "{", 0);
        kstr(o, -1, "name", &m->name, &f);
        kstr(o, -1, "type", &m->type, &f);
        kstr(o, -1, "value", &m->value, &f);
        kstr(o, -1, "doc", &m->doc, &f);
        pstrcatc(o, '}');
    }
    pstrcatc(o, ']');
    pstrcatc(o, '\n');
    indent(o, d);
    pstrcatc(o, '}');
}

static void entry_json(pstring_t *o, int d, nd_module *mod, nd_entry *e) {
    bool first = true;
    pstrcats(o, "{\n", 2);
    kstr(o, d + 1, "id", &e->id, &first);
    kstr(o, d + 1, "name", &e->name, &first);
    key(o, d + 1, "kind", &first);
    nd_printf(o, "\"%s\"", kind_name(e->kind));
    key(o, d + 1, "group", &first);
    if (e->group >= 0)
        str(o, &vecptr(mod->groups, (size_t)e->group)->name);
    else
        pstrcats(o, "null", 4);
    key(o, d + 1, "loc", &first);
    nd_printf(
        o,
        "{\"file\": \"%!json%s\", \"line\": %zu}",
        e->loc.file ? e->loc.file : "",
        e->loc.line
    );
    kstr(o, d + 1, "summary", &e->summary, &first);
    kstr(o, d + 1, "content", &e->content, &first);
    kstr(o, d + 1, "prototype", &e->prototype, &first);

    key(o, d + 1, "decls", &first);
    pstrcats(o, "[\n", 2);
    for (size_t i = 0; i < veclen(e->decls); i++) {
        if (i)
            pstrcats(o, ",\n", 2);
        indent(o, d + 2);
        decl_json(o, d + 2, vecptr(e->decls, i));
    }
    pstrcatc(o, '\n');
    indent(o, d + 1);
    pstrcatc(o, ']');

    key(o, d + 1, "params", &first);
    pstrcatc(o, '[');
    for (size_t i = 0; i < veclen(e->params); i++) {
        nd_param_doc *p = vecptr(e->params, i);
        bool f = true;
        pstrcats(o, i ? ", {" : "{", 0);
        kstr(o, -1, "name", &p->name, &f);
        kstr(o, -1, "type", &p->type, &f);
        kstr(o, -1, "description", &p->description, &f);
        pstrcatc(o, '}');
    }
    pstrcatc(o, ']');

    kstr(o, d + 1, "returns", &e->returns, &first);
    kstr(o, d + 1, "errors", &e->errors, &first);
    kstr(o, d + 1, "throws", &e->throws, &first);
    pstrcatc(o, '\n');
    indent(o, d);
    pstrcatc(o, '}');
}

static void module_json(pstring_t *o, int d, nd_module *mod) {
    bool first = true;
    pstrcats(o, "{\n", 2);
    kstr(o, d + 1, "id", &mod->id, &first);
    kstr(o, d + 1, "name", &mod->name, &first);
    kstr(o, d + 1, "path", &mod->path, &first);
    kstr(o, d + 1, "content", &mod->content, &first);

    key(o, d + 1, "groups", &first);
    pstrcatc(o, '[');
    for (size_t g = 0; g < veclen(mod->groups); g++) {
        nd_group *grp = vecptr(mod->groups, g);
        bool f = true;
        pstrcats(o, g ? ", {" : "{", 0);
        kstr(o, -1, "name", &grp->name, &f);
        key(o, -1, "entries", &f);
        pstrcatc(o, '[');
        for (size_t i = 0; i < veclen(grp->entries); i++) {
            if (i)
                pstrcats(o, ", ", 2);
            str(o, &vecptr(mod->entries, vecget(grp->entries, i))->id);
        }
        pstrcats(o, "]}", 2);
    }
    pstrcatc(o, ']');

    key(o, d + 1, "entries", &first);
    pstrcats(o, "[\n", 2);
    for (size_t i = 0; i < veclen(mod->entries); i++) {
        if (i)
            pstrcats(o, ",\n", 2);
        indent(o, d + 2);
        entry_json(o, d + 2, mod, vecptr(mod->entries, i));
    }
    pstrcatc(o, '\n');
    indent(o, d + 1);
    pstrcatc(o, ']');
    pstrcatc(o, '\n');
    indent(o, d);
    pstrcatc(o, '}');
}

int nd_format_json(nd_ctx *ctx, nd_document *doc, const nd_options *opts) {
    pstring_t out;
    if (nd_buf(ctx, &out))
        return ND_ENOMEM;
    pstrcats(&out, "{\n  \"modules\": [\n", 0);
    for (size_t i = 0; i < veclen(doc->modules); i++) {
        if (i)
            pstrcats(&out, ",\n", 2);
        indent(&out, 2);
        module_json(&out, 2, vecptr(doc->modules, i));
    }
    pstrcats(&out, "\n  ]\n}\n", 0);
    return nd_format_write(ctx, NULL, opts->output, &out);
}
