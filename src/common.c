/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "common.h"

#include "args.h"

#include <allocator_std.h>
#include <stdio.h>

#include <pstring/pattern/pcre2.h>

static void *memory_fn(
    allocator_t *self, void *ptr, size_t old, size_t size, size_t zalign
) {
    nd_memory *memory = (nd_memory *)self;
    if (ptr == (void *)self)
        ptr = memory->inner;
    void *out = allocator_call(memory->inner, ptr, old, size, zalign);
    if (!out && size > 0)
        memory->failed = true;
    return out;
}

int nd_ctx_init(nd_ctx *ctx, const struct nd_options *opts) {
    if (!ctx)
        return ND_EINVAL;
    memset(ctx, 0, sizeof(*ctx));
    arena_allocator_init(&ctx->arena, &standard_allocator);
    nd_memory memory = { { &memory_fn }, &ctx->arena.alloc, false };
    memcpy(&ctx->memory, &memory, sizeof(memory));
    ctx->alloc = &ctx->memory.alloc;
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
    if (ctx->muted)
        return;
    char message[1024];
    vsnprintf(message, sizeof(message), fmt, args);
    ctx->warnings++;

    if (loc.file && loc.line)
        pf_cli_errorf(&ctx->cli, "%s:%zu: ", loc.file, loc.line);
    else if (loc.file)
        pf_cli_errorf(&ctx->cli, "%s: ", loc.file);
    pf_cli_ecprintf(&ctx->cli, PF_CLI_BOLD | PF_FG_MAGENTA, "warning:");
    pf_cli_errorf(&ctx->cli, " %s\n", message);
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

iter_hash_t nd_hash(const void *item, void *user) {
    const pstring_t *s = item;
    (void)user;
    return iter_hash_bytes(pstrbuf(s), pstrlen(s));
}

int nd_equal(const void *a, const void *b, void *user) {
    (void)user;
    return pstrequal(a, b);
}

pstring_t nd_trim(const pstring_t *s) {
    /* a slice is only narrowed, its text is never moved */
    pstring_t out = nd_slice(pstrbuf(s), pstrlen(s));
    pstrstrip(&out, NULL);
    return out;
}

int nd_printf(pstring_t *dst, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int rc = pstrfmtv(dst, fmt, args);
    va_end(args);
    return rc ? ND_ENOMEM : ND_OK;
}
