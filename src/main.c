/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "args.h"
#include "common.h"
#include "format/format.h"
#include "transform.h"

int main(int argc, char *argv[]) {
    nd_options opts;
    nd_ctx ctx = { 0 };
    memset(&opts, 0, sizeof(opts));

    /* Options need the arena (vectors) and the context needs the options:
       the context only keeps a pointer, so the struct is filled in later. */
    if (nd_ctx_init(&ctx, &opts) != ND_OK)
        return 2;

    int rc = nd_args_parse(&ctx, argc, argv, &opts);
    if (rc != ND_OK) {
        nd_ctx_free(&ctx);
        return rc > 0 ? 0 : 2;
    }

    nd_document doc;
    int status = nd_document_init(&ctx, &doc) == ND_OK ? 0 : 1;

    for (size_t i = 0; i < veclen(opts.inputs); i++) {
        const char *path = vecget(opts.inputs, i);
        if (nd_transform_file(&ctx, path, &doc) != ND_OK)
            status = 1;
    }
    if (status == 0 && nd_document_index(&ctx, &doc) != ND_OK)
        status = 1;
    if (status == 0 && nd_format_document(&ctx, &doc, &opts) != ND_OK)
        status = 1;
    if (ctx.memory.failed) {
        nd_warn(&ctx, (nd_loc) { 0 }, "out of memory");
        status = 1;
    }
    if (status == 0 && opts.strict && ctx.warnings > 0)
        status = 1;

    nd_ctx_free(&ctx);
    return status;
}
