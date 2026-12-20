/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "common.h"

#include "args.h"

#include <allocator_std.h>
#include <cpolyfill/ctype.h>
#include <stdio.h>
#include <string.h>

#include <pstring/pattern/pcre2.h>

int nd_ctx_init(nd_ctx *ctx, const struct nd_options *opts) {
    if (!ctx)
        return ND_EINVAL;
    memset(ctx, 0, sizeof(*ctx));
    arena_allocator_init(&ctx->arena, &standard_allocator);
    ctx->alloc = &ctx->arena.alloc;
    ctx->opts = opts;
    pf_cli_init(&ctx->cli, NULL);

    /* "pcre/.../" and the generic "re/.../" prefixes. */
    int rc = pstrexpr_register_pcre2(NULL);
    if (rc != PSTRING_OK && rc != PSTRING_EEXIST)
        return ND_EINVAL;
    return ND_OK;
}

void nd_ctx_free(nd_ctx *ctx) {
    if (!ctx)
        return;
    pstrexpr_cache_clear();
    arena_allocator_free(&ctx->arena);
    pf_cli_free(&ctx->cli);
}

void nd_vwarn(nd_ctx *ctx, nd_loc loc, const char *fmt, va_list args) {
    char message[1024];
    vsnprintf(message, sizeof(message), fmt, args);
    ctx->warnings++;

    if (loc.file && loc.line)
        pf_cli_ecprintf(
            &ctx->cli, 0, "%s:%zu: warning: %s\n", loc.file, loc.line, message
        );
    else if (loc.file)
        pf_cli_ecprintf(&ctx->cli, 0, "%s: warning: %s\n", loc.file, message);
    else
        pf_cli_ecprintf(&ctx->cli, 0, "warning: %s\n", message);
}

void nd_warn(nd_ctx *ctx, nd_loc loc, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    nd_vwarn(ctx, loc, fmt, args);
    va_end(args);
}

int nd_buf(nd_ctx *ctx, pstring_t *out) {
    memset(out, 0, sizeof(*out));
    return pstralloc(out, 64, ctx->alloc) ? ND_ENOMEM : ND_OK;
}

int nd_dup(nd_ctx *ctx, pstring_t *out, const pstring_t *src) {
    memset(out, 0, sizeof(*out));
    if (pstralloc(out, pstrlen(src) + 1, ctx->alloc))
        return ND_ENOMEM;
    if (pstrcat(out, src))
        return ND_ENOMEM;
    return ND_OK;
}

const char *nd_cstr(nd_ctx *ctx, const pstring_t *s) {
    size_t len = pstrlen(s);
    char *buf = allocate(ctx->alloc, len + 1);
    if (!buf)
        return "";
    memcpy(buf, pstrbuf(s), len);
    buf[len] = '\0';
    return buf;
}

pstring_t nd_trim(const pstring_t *s) {
    const char *p = pstrbuf(s);
    size_t len = pstrlen(s);
    while (len && pf_isspace((unsigned char)*p)) {
        p++;
        len--;
    }
    while (len && pf_isspace((unsigned char)p[len - 1]))
        len--;
    return nd_slice(p, len);
}

int nd_printf(pstring_t *dst, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int rc = pstrfmtv(dst, fmt, args);
    va_end(args);
    return rc ? ND_ENOMEM : ND_OK;
}
