/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "scan.h"

const char *nd_skip_literal(const char *p, const char *end) {
    char quote = *p++;
    while (p < end && *p != quote) {
        if (*p == '\\' && p + 1 < end)
            p++;
        else if (*p == '\n')
            return p;
        p++;
    }
    return p < end ? p + 1 : end;
}

const char *nd_skip_opaque(const char *p, const char *end) {
    if (p >= end)
        return p;
    if (*p == '"' || *p == '\'')
        return nd_skip_literal(p, end);
    if (*p != '/' || p + 1 >= end)
        return p;
    if (p[1] == '/')
        return nd_line_end(p, end);
    if (p[1] == '*') {
        pstring_t rest = nd_slice(p + 2, (size_t)(end - p - 2));
        const char *close = pstrstr(&rest, PSTR("*/"));
        return close ? close + 2 : end;
    }
    return p;
}

const char *nd_line_end(const char *p, const char *end) {
    const char *eol = p < end ? memchr(p, '\n', (size_t)(end - p)) : NULL;
    return eol ? eol : end;
}

/* Number of blanks at the start of the line. */
static size_t indentation(const char *line, size_t len) {
    size_t n = 0;
    while (n < len && (line[n] == ' ' || line[n] == '\t'))
        n++;
    return n;
}

int nd_dedent(nd_ctx *ctx, const pstring_t *text, pstring_t *out) {
    const char *base = pstrbuf(text);
    const char *end = base + pstrlen(text);
    const char *first = nd_line_end(base, end);
    size_t shared = SIZE_MAX;

    for (const char *p = first; p < end; p = nd_line_end(p, end)) {
        p++;
        size_t len = (size_t)(nd_line_end(p, end) - p);
        size_t indent = indentation(p, len);
        if (indent < len && indent < shared)
            shared = indent;
    }

    if (nd_buf(ctx, out))
        return ND_ENOMEM;
    for (const char *p = base;;) {
        const char *eol = nd_line_end(p, end);
        size_t len = (size_t)(eol - p);
        if (p != base) {
            size_t indent = indentation(p, len);
            size_t cut = indent < shared ? indent : shared;
            p += cut;
            len -= cut;
        }
        while (len && (p[len - 1] == ' ' || p[len - 1] == '\t'))
            len--;
        nd_cat(out, p, len);
        if (eol == end)
            return ND_OK;
        pstrcatc(out, '\n');
        p = eol + 1;
    }
}

int nd_comment_text(nd_ctx *ctx, const pstring_t *body, pstring_t *out) {
    const char *base = pstrbuf(body);
    const char *end = base + pstrlen(body);
    pstring_t plain;
    if (nd_buf(ctx, &plain))
        return ND_ENOMEM;

    for (const char *p = base;;) {
        const char *eol = nd_line_end(p, end);
        size_t indent = indentation(p, (size_t)(eol - p));
        if (p == base) {
            p += indent;
        } else if (p + indent < eol && p[indent] == '*') {
            p += indent + 1;
            if (p < eol && *p == ' ')
                p++;
        }
        nd_cat(&plain, p, (size_t)(eol - p));
        if (eol == end)
            break;
        pstrcatc(&plain, '\n');
        p = eol + 1;
    }
    return nd_dedent(ctx, &plain, out);
}

bool nd_fence_line(nd_fence *fence, const char *line, size_t len) {
    size_t i = indentation(line, len);
    char mark = i < len ? line[i] : 0;
    size_t run = 0;
    while (i + run < len && line[i + run] == mark)
        run++;

    bool candidate = (mark == '`' || mark == '~') && run >= 3;
    const char *info = line + i + run;
    size_t rest = len - i - run;

    if (!fence->mark) {
        /* "```code```" on one line is a code span, not a fence */
        if (!candidate || (mark == '`' && memchr(info, '`', rest)))
            return false;
        fence->mark = mark;
        fence->length = run;
    } else if (
        candidate && mark == fence->mark && run >= fence->length
        && indentation(info, rest) == rest
    ) {
        fence->mark = 0;
    }
    return true;
}
