/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "format.h"

#include <errno.h>
#include <stdio.h>

#include <cpolyfill/ctype.h>
#include <cpolyfill/fs.h>

static const nd_format formats[] = {
    [ND_FORMAT_JSON] = { "json", "json", nd_format_json },
    [ND_FORMAT_MARKDOWN] = { "md", "md", nd_format_markdown },
    [ND_FORMAT_HTML] = { "html", "html", nd_format_html },
    [ND_FORMAT_ROFF] = { "man", "3", nd_format_roff },
};

const nd_format *nd_format_get(enum nd_format_id id) { return &formats[id]; }

const nd_format *nd_format_find(const char *name) {
    if (!name)
        return NULL;
    if (strcmp(name, "markdown") == 0)
        name = "md";
    else if (strcmp(name, "roff") == 0)
        name = "man";
    for (size_t i = 0; i < sizeof(formats) / sizeof(formats[0]); i++) {
        if (strcmp(formats[i].name, name) == 0)
            return &formats[i];
    }
    return NULL;
}

static int make_dirs(nd_ctx *ctx, const char *dir) {
    pstring_t dirs = nd_lit(dir);
    char *copy = (char *)nd_cstr(ctx, &dirs);
    for (char *p = copy + 1; *p; p++) {
        if (*p != '/')
            continue;
        *p = '\0';
        if (pf_mkdir(copy, 0777) && errno != EEXIST)
            return ND_EIO;
        *p = '/';
    }
    if (pf_mkdir(copy, 0777) && errno != EEXIST)
        return ND_EIO;
    return ND_OK;
}

int nd_format_write(
    nd_ctx *ctx, const char *dir, const char *path, const pstring_t *data
) {
    bool to_stdout = !dir && (!path || strcmp(path, "-") == 0);
    if (to_stdout) {
        fwrite(pstrbuf(data), 1, pstrlen(data), stdout);
        return ferror(stdout) ? ND_EIO : ND_OK;
    }

    pstring_t full;
    if (nd_buf(ctx, &full))
        return ND_ENOMEM;
    if (dir) {
        if (make_dirs(ctx, dir)) {
            nd_warn(
                ctx,
                (nd_loc) { dir, 0 },
                "cannot create directory: %s",
                strerror(errno)
            );
            return ND_EIO;
        }
        nd_printf(&full, "%s/", dir);
    }
    if (path)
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
    bool fence = false;
    while (p < end) {
        const char *eol = memchr(p, '\n', (size_t)(end - p));
        size_t len = eol ? (size_t)(eol - p) : (size_t)(end - p);
        const char *t = p;
        while (t < p + len && *t == ' ')
            t++;
        if (len >= 3
            && (strncmp(t, "```", 3) == 0 || strncmp(t, "~~~", 3) == 0))
            fence = !fence;
        if (!fence && t < p + len && *t == '#') {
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
