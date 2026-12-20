/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "format.h"

#include "scan.h"
#include "transform.h"

#include <errno.h>
#include <stdio.h>

#include <cpolyfill/ctype.h>
#include <cpolyfill/errno.h>
#include <cpolyfill/fs.h>

int nd_format_document(nd_ctx *ctx, nd_document *doc, const nd_options *opts) {
    switch (opts->format) {
    case ND_FORMAT_JSON:
        return nd_format_json(ctx, doc, opts);
    case ND_FORMAT_MARKDOWN:
        return nd_format_markdown(ctx, doc, opts);
    case ND_FORMAT_HTML:
        return nd_format_html(ctx, doc, opts);
    case ND_FORMAT_ROFF:
        return nd_format_roff(ctx, doc, opts);
    }
    return ND_EINVAL;
}

static int write_stdout(nd_ctx *ctx, const pstring_t *data) {
    size_t size = pstrlen(data);
    /* errors such as a full disk may only show up when flushing */
    if (fwrite(pstrbuf(data), 1, size, stdout) != size || fflush(stdout)) {
        nd_warn(
            ctx, (nd_loc) { 0 }, "cannot write output: %s", strerror(errno)
        );
        return ND_EIO;
    }
    return ND_OK;
}

int nd_format_write(
    nd_ctx *ctx, const char *dir, const char *path, const pstring_t *data
) {
    if (ctx->memory.failed)
        return ND_ENOMEM; /* `data` may be incomplete */
    if (!dir && (!path || strcmp(path, "-") == 0))
        return write_stdout(ctx, data);

    pstring_t full;
    if (nd_buf(ctx, &full))
        return ND_ENOMEM;
    if (dir) {
        int rc = pf_mkdirs(dir, 0777);
        if (rc) {
            nd_warn(
                ctx,
                (nd_loc) { dir, 0 },
                "cannot create directory: %s",
                pf_strerror(rc)
            );
            return ND_EIO;
        }
        nd_printf(&full, "%s/", dir);
    }
    pstrcats(&full, path, 0);

    const char *cpath = nd_cstr(ctx, &full);
    if (pstrwriteall(data, cpath)) {
        nd_warn(ctx, (nd_loc) { cpath, 0 }, "cannot write file");
        return ND_EIO;
    }
    return ND_OK;
}

static int append_file(nd_ctx *ctx, const char *path, pstring_t *out) {
    if (!path)
        return ND_OK;
    if (pstrreadall(out, path)) {
        nd_warn(ctx, (nd_loc) { path, 0 }, "cannot read file");
        return ND_EIO;
    }
    return ND_OK;
}

int nd_format_header(nd_ctx *ctx, const nd_options *opts, pstring_t *out) {
    return append_file(ctx, opts->header_file, out);
}

int nd_format_footer(nd_ctx *ctx, const nd_options *opts, pstring_t *out) {
    return append_file(ctx, opts->footer_file, out);
}

pstring_t nd_format_title(nd_document *doc, const nd_options *opts) {
    if (opts->title)
        return nd_lit(opts->title);
    if (doc->modules && veclen(doc->modules) == 1)
        return vecptr(doc->modules, 0)->name;
    return nd_lit("API reference");
}

const char *nd_kind_name(enum nd_decl_kind kind) {
    switch (kind) {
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

bool nd_format_any_described(vec(nd_param_doc) items) {
    for (size_t i = 0; i < veclen(items); i++) {
        if (!nd_empty(&vecptr(items, i)->description))
            return true;
    }
    return false;
}

void nd_format_sections(const nd_entry *e, nd_section out[ND_SECTION_COUNT]) {
    const nd_section sections[ND_SECTION_COUNT] = {
        { "Returns", "Return value", &e->returns },
        { "Errors", "Errors", &e->errors },
        { "Throws", "Exceptions", &e->throws },
        { "Since", "History", &e->since },
        { "See also", "See also", &e->see_also },
    };
    memcpy(out, sections, sizeof(sections));
}

void nd_format_anchor(
    const nd_links *links,
    const nd_module *mod,
    const nd_entry *e,
    pstring_t *out
) {
    if (!links->split && veclen(links->doc->modules) > 1)
        nd_printf(out, "%P-", &mod->id);
    pstrcat(out, &e->id);
}

bool nd_format_href(
    const nd_links *links, const pstring_t *code, pstring_t *out
) {
    pstring_t name = *code;
    size_t n = pstrlen(code);
    if (n > 2 && memcmp(pstrbuf(code) + n - 2, "()", 2) == 0)
        name = nd_slice(pstrbuf(code), n - 2);

    const nd_symbol *found = nd_document_find(links->doc, links->module, &name);
    if (!found || found->entry == links->entry)
        return false;
    if (links->split && found->module != links->module)
        nd_printf(out, "%P.%s", &found->module->id, links->extension);
    pstrcatc(out, '#');
    nd_format_anchor(links, found->module, found->entry, out);
    return true;
}

int nd_format_each_group(
    nd_ctx *ctx, nd_module *mod, nd_group_fn *fn, void *user
) {
    size_t total = veclen(mod->entries);
    size_t *loose = allocate(ctx->alloc, (total + 1) * sizeof(size_t));
    size_t count = 0;
    if (!loose)
        return ND_ENOMEM;
    for (size_t i = 0; i < total; i++) {
        if (vecptr(mod->entries, i)->group < 0)
            loose[count++] = i;
    }
    pstring_t none = { 0 };
    if (count) {
        int rc = fn(&none, mod, loose, count, user);
        if (rc)
            return rc;
    }
    for (size_t g = 0; g < veclen(mod->groups); g++) {
        nd_group *group = vecptr(mod->groups, g);
        size_t n = veclen(group->entries);
        if (!n)
            continue;
        int rc = fn(&group->name, mod, vecitems(group->entries), n, user);
        if (rc)
            return rc;
    }
    return ND_OK;
}

int nd_format_shift_headings(
    nd_ctx *ctx, const pstring_t *markdown, int by, pstring_t *out
) {
    if (nd_buf(ctx, out))
        return ND_ENOMEM;
    const char *p = pstrbuf(markdown);
    const char *end = p + pstrlen(markdown);
    nd_fence fence = { 0 };
    while (p < end) {
        const char *eol = memchr(p, '\n', (size_t)(end - p));
        size_t len = eol ? (size_t)(eol - p) : (size_t)(end - p);
        const char *t = p;
        while (t < p + len && *t == ' ')
            t++;
        if (!nd_fence_line(&fence, p, len) && t < p + len && *t == '#') {
            size_t level = 0;
            while (t + level < p + len && t[level] == '#')
                level++;
            if (level <= 6 && (t + level == p + len || t[level] == ' ')) {
                size_t nl = level + (size_t)by > 6 ? 6 : level + (size_t)by;
                for (size_t i = 0; i < nl; i++)
                    pstrcatc(out, '#');
                nd_cat(out, t + level, len - (size_t)(t + level - p));
                goto next;
            }
        }
        nd_cat(out, p, len);
    next:
        if (eol)
            pstrcatc(out, '\n');
        p = eol ? eol + 1 : end;
    }
    return ND_OK;
}

int nd_format_oneline(nd_ctx *ctx, const pstring_t *text, pstring_t *out) {
    if (nd_buf(ctx, out))
        return ND_ENOMEM;
    const char *p = pstrbuf(text);
    size_t n = pstrlen(text);
    bool space = false;
    for (size_t i = 0; i < n; i++) {
        char c = p[i];
        if (pf_isspace((unsigned char)c)) {
            space = true;
            continue;
        }
        if (space && pstrlen(out))
            pstrcatc(out, ' ');
        space = false;
        pstrcatc(out, c);
        if (c == '.' && (i + 1 == n || pf_isspace((unsigned char)p[i + 1])))
            break;
    }
    return ND_OK;
}
