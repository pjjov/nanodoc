/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

/** Module: Documentation coverage (--undocumented)

    Looks at the text that no comment documents and warns about the public
    declarations in it. Skipped, because they need no documentation:

    - names starting with an underscore, and `static_assert`,
    - macros without a value, such as include guards,
    - forward declarations (`struct foo;`),
    - names that are documented elsewhere in the same file,
    - anything the parser does not understand.
*/
#ifndef NANODOC_CHECK_H
#define NANODOC_CHECK_H

#include "common.h"

int nd_check_undocumented(
    nd_ctx *ctx,
    const char *path,
    const pstring_t *source,
    const nd_settings *settings,
    vec(pstring_t) gaps,
    nd_module *mod
);

#endif /* NANODOC_CHECK_H */
