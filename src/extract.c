/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "extract.h"

#include <cpolyfill/ctype.h>
#include <cpolyfill/string.h>

#define KEYWORD_PATTERN "pcre#^([a-zA-Z0-9_/-]+):[ \t]*(.*)$#"

/* ------------------------------------------------------------------------ */
/* Keywords                                                                  */
/* ------------------------------------------------------------------------ */

static const char *const keyword_names[] = { "",
#define X(id, spelling) spelling,
                                             ND_KEYWORDS(X)
#undef X
};

enum nd_keyword_id nd_keyword_lookup(const pstring_t *name) {
    size_t len = pstrlen(name);
    for (int i = ND_KW_NONE + 1; i < ND_KW_COUNT; i++) {
        if (strlen(keyword_names[i]) == len
            && strncasecmp(keyword_names[i], pstrbuf(name), len) == 0)
            return (enum nd_keyword_id)i;
    }
    return ND_KW_NONE;
}

const char *nd_keyword_name(enum nd_keyword_id id) {
    return (id > ND_KW_NONE && id < ND_KW_COUNT) ? keyword_names[id] : "";
}

int nd_settings_init(nd_ctx *ctx, nd_settings *settings) {
    memset(settings, 0, sizeof(*settings));
    settings->strip = vecnew(pstring_t, ctx->alloc);
    return settings->strip ? ND_OK : ND_ENOMEM;
}

/* ------------------------------------------------------------------------ */
/* Scanning helpers                                                          */
/* ------------------------------------------------------------------------ */

/* Returns the pointer after the string/char literal starting at `p`. */
static const char *skip_quoted(const char *p, const char *end) {
    char quote = *p++;
    while (p < end && *p != quote) {
        if (*p == '\\' && p + 1 < end)
            p++;
        else if (*p == '\n')
            return p; /* unterminated: stop at the line end */
        p++;
    }
    return p < end ? p + 1 : end;
}

/* Returns the pointer after the comment starting at `p` (block or line). */
static const char *skip_comment(const char *p, const char *end) {
    if (p[1] == '/') {
        while (p < end && *p != '\n')
            p++;
        return p;
    }
    pstring_t rest = nd_slice(p + 2, (size_t)(end - p - 2));
    char *close = pstrstr(&rest, PSTR("*/"));
    return close ? close + 2 : end;
}

size_t nd_extract_block(const pstring_t *text, pstring_t *block) {
    const char *base = pstrbuf(text);
    const char *end = base + pstrlen(text);
    const char *p = base;

    while (p < end && (*p == ' ' || *p == '\t' || *p == '\n'))
        p++;
    if (p < end && *p == '\n')
        p++;

    const char *start = p;
    const char *stop = end;
    const char *next = end;
    int depth = 0;
    bool bol = true;

    while (p < end) {
        char c = *p;

        if (c == '\n') {
            if (depth == 0) {
                const char *q = p + 1;
                while (q < end && (*q == ' ' || *q == '\t'))
                    q++;
                if (q >= end || *q == '\n') {
                    stop = p;
                    next = q < end ? q + 1 : end;
                    break;
                }
            }
            bol = true;
            p++;
            continue;
        }

        if (c == ' ' || c == '\t' || c == '\n') {
            p++;
            continue;
        }

        if (bol && depth == 0 && c == '/' && p + 3 < end && p[1] == '*'
            && p[2] == '*' && p[3] != '*' && p[3] != '/' && p[3] != '<') {
            stop = p;
            next = p;
            break;
        }
        bol = false;

        if (c == '"' || c == '\'') {
            p = skip_quoted(p, end);
        } else if (c == '/' && p + 1 < end && (p[1] == '*' || p[1] == '/')) {
            p = skip_comment(p, end);
        } else if (
            c == '\\' && p + 1 < end
            && (p[1] == '\n' || (p[1] == '\n' && p + 2 < end))
        ) {
            p += (p[1] == '\n') ? 3 : 2; /* line continuation */
        } else {
            if (c == '(' || c == '{' || c == '[')
                depth++;
            else if ((c == ')' || c == '}' || c == ']') && depth > 0)
                depth--;
            p++;
        }
    }

    pstring_t raw = nd_slice(start, (size_t)(stop - start));
    *block = nd_trim(&raw);
    return (size_t)(next - base);
}

/* ------------------------------------------------------------------------ */
/* Files                                                                     */
/* ------------------------------------------------------------------------ */

int nd_extract_read(nd_ctx *ctx, const char *path, pstring_t *out) {
    memset(out, 0, sizeof(*out));
    if (pstralloc(out, 4096, ctx->alloc))
        return ND_ENOMEM;
    if (pstrreadall(out, path)) {
        nd_warn(ctx, (nd_loc) { path, 0 }, "cannot read file");
        return ND_EIO;
    }
    return ND_OK;
}

/* ------------------------------------------------------------------------ */
/* Keyword lines                                                             */
/* ------------------------------------------------------------------------ */

/* Finds the end of the line at `p`: returns the pointer to '
' or `end`. */
static const char *line_end(const char *p, const char *end) {
    while (p < end && *p != '\n')
        p++;
    return p;
}

int nd_extract_keyword_line(
    nd_ctx *ctx, nd_loc loc, pstring_t *cursor, vec(nd_keyword) out
) {
    const char *base = pstrbuf(cursor);
    const char *end = base + pstrlen(cursor);
    const char *eol = line_end(base, end);
    pstring_t line = nd_slice(base, (size_t)(eol - base));

    pstring_t items[3];
    pstrarray_t caps = { .capacity = 3, .items = items };
    if (pstrmatch(KEYWORD_PATTERN, &line, &caps) != PSTRING_TRUE
        || caps.length < 3)
        return ND_EPARSE;

    /* Every slash-separated part has to be a keyword. */
    enum nd_keyword_id ids[ND_KW_COUNT];
    size_t count = 0;
    pstring_t names = items[1];
    const char *np = pstrbuf(&names);
    const char *ne = np + pstrlen(&names);
    while (np <= ne) {
        const char *slash = np;
        while (slash < ne && *slash != '/')
            slash++;
        pstring_t part = nd_slice(np, (size_t)(slash - np));
        enum nd_keyword_id id = nd_keyword_lookup(&part);
        if (id == ND_KW_NONE || count >= ND_KW_COUNT)
            return ND_EPARSE;
        ids[count++] = id;
        np = slash + 1;
    }

    pstring_t value = items[2];
    const char *next = eol;

    if (pstrlen(&value) > 0 && pstrbuf(&value)[0] == '"') {
        /* Quoted value, possibly spanning lines. */
        const char *q = pstrbuf(&value) + 1;
        const char *open = q;
        while (q < end && *q != '"') {
            if (*q == '\\' && q + 1 < end)
                q++;
            q++;
        }
        if (q >= end) {
            nd_warn(ctx, loc, "unterminated quoted keyword value");
            return ND_EPARSE;
        }
        pstring_t raw = nd_slice(open, (size_t)(q - open));
        pstring_t decoded;
        if (nd_buf(ctx, &decoded))
            return ND_ENOMEM;
        if (pstrdec_cstring(&decoded, &raw)) {
            nd_warn(ctx, loc, "invalid escape sequence in quoted value");
            if (nd_dup(ctx, &decoded, &raw))
                return ND_ENOMEM;
        }
        value = decoded;
        next = line_end(q + 1, end);
    } else {
        value = nd_trim(&value);
    }

    for (size_t i = 0; i < count; i++) {
        nd_keyword kw = { .id = ids[i], .value = value, .loc = loc };
        vecpush(out, &kw, 1);
    }

    size_t used = (size_t)(next - base) + (next < end ? 1 : 0);
    *cursor = nd_slice(base + used, pstrlen(cursor) - used);
    return ND_OK;
}

/* ------------------------------------------------------------------------ */
/* Settings                                                                  */
/* ------------------------------------------------------------------------ */

static void apply_bool(nd_ctx *ctx, const nd_keyword *kw, bool *current) {
    const pstring_t *v = &kw->value;
    if (nd_empty(v) || nd_eq(v, "true") || nd_eq(v, "yes") || nd_eq(v, "on")
        || nd_eq(v, "1"))
        *current = true;
    else if (
        nd_eq(v, "false") || nd_eq(v, "no") || nd_eq(v, "off") || nd_eq(v, "0")
    )
        *current = false;
    else if (nd_eq(v, "toggle"))
        *current = !*current;
    else
        nd_warn(
            ctx,
            kw->loc,
            "%s expects true, false or toggle, got '%.*s'",
            nd_keyword_name(kw->id),
            (int)pstrlen(v),
            pstrbuf(v)
        );
}

static void apply_prototype(
    nd_ctx *ctx, const nd_keyword *kw, enum nd_proto_mode *mode
) {
    const pstring_t *v = &kw->value;
    if (nd_empty(v) || nd_eq(v, "true"))
        *mode = ND_PROTO_ON;
    else if (nd_eq(v, "false"))
        *mode = ND_PROTO_OFF;
    else if (nd_eq(v, "once"))
        *mode = ND_PROTO_ONCE;
    else if (nd_eq(v, "toggle"))
        *mode = *mode == ND_PROTO_ON ? ND_PROTO_OFF : ND_PROTO_ON;
    else
        nd_warn(
            ctx,
            kw->loc,
            "Custom-prototype expects true, false, toggle or once, got '%.*s'",
            (int)pstrlen(v),
            pstrbuf(v)
        );
}

/* Copy-on-write so comments extracted earlier keep their snapshot. */
static int add_strip(
    nd_ctx *ctx, nd_settings *settings, const pstring_t *list
) {
    vec(pstring_t) copy = vecnew(pstring_t, ctx->alloc);
    if (!copy)
        return ND_ENOMEM;
    for (size_t i = 0; i < veclen(settings->strip); i++) {
        pstring_t item = vecget(settings->strip, i);
        vecpush(copy, &item, 1);
    }

    const char *p = pstrbuf(list);
    const char *end = p + pstrlen(list);
    while (p < end) {
        while (p < end && (pf_isspace((unsigned char)*p) || *p == ','))
            p++;
        const char *word = p;
        while (p < end && !pf_isspace((unsigned char)*p) && *p != ',')
            p++;
        if (p > word) {
            pstring_t item = nd_slice(word, (size_t)(p - word));
            vecpush(copy, &item, 1);
        }
    }
    settings->strip = copy;
    return ND_OK;
}

static void apply_keywords(
    nd_ctx *ctx, nd_settings *settings, vec(nd_keyword) keywords
) {
    for (size_t i = 0; i < veclen(keywords); i++) {
        const nd_keyword *kw = vecptr(keywords, i);
        switch (kw->id) {
        case ND_KW_ENABLE_MACRO_GENERICS:
            apply_bool(ctx, kw, &settings->macro_generics);
            break;
        case ND_KW_ENABLE_DECL_VARIANTS:
            apply_bool(ctx, kw, &settings->decl_variants);
            break;
        case ND_KW_CUSTOM_PROTOTYPE:
            apply_prototype(ctx, kw, &settings->custom_prototype);
            break;
        case ND_KW_STRIP_DECLARATION:
            add_strip(ctx, settings, &kw->value);
            break;
        default:
            break;
        }
    }
}

static bool is_state_keyword(enum nd_keyword_id id) {
    switch (id) {
    case ND_KW_GROUP:
    case ND_KW_MODULE:
    case ND_KW_FILE:
    case ND_KW_TITLE:
    case ND_KW_ENABLE_MACRO_GENERICS:
    case ND_KW_ENABLE_DECL_VARIANTS:
    case ND_KW_CUSTOM_PROTOTYPE:
    case ND_KW_STRIP_DECLARATION:
        return true;
    default:
        return false;
    }
}

static bool is_module_keyword(enum nd_keyword_id id) {
    return id == ND_KW_MODULE || id == ND_KW_FILE || id == ND_KW_TITLE;
}

/* ------------------------------------------------------------------------ */
/* Comment bodies                                                            */
/* ------------------------------------------------------------------------ */

/* Removes the comment decoration of `body` (everything between the opener
   and the closer) and dedents it. */
static int clean_body(nd_ctx *ctx, const pstring_t *body, pstring_t *out) {
    const char *p = pstrbuf(body);
    const char *end = p + pstrlen(body);

    struct line {
        const char *text;
        size_t len;
    };
    vec(struct line) lines = vecnew(struct line, ctx->alloc);
    size_t min_indent = (size_t)-1;

    for (size_t n = 0; p <= end; n++) {
        const char *eol = line_end(p, end);
        const char *s = p;
        size_t len = (size_t)(eol - p);
        while (len && s[len - 1] == '\n')
            len--;

        if (n == 0) {
            while (len && (*s == ' ' || *s == '	')) {
                s++;
                len--;
            }
        } else {
            const char *t = s;
            size_t tl = len;
            while (tl && (*t == ' ' || *t == '	')) {
                t++;
                tl--;
            }
            if (tl && *t == '*') {
                s = t + 1;
                len = tl - 1;
                if (len && *s == ' ') {
                    s++;
                    len--;
                }
            }
            size_t indent = 0;
            while (indent < len && (s[indent] == ' ' || s[indent] == '	'))
                indent++;
            if (indent < len && indent < min_indent)
                min_indent = indent;
        }
        struct line l = { s, len };
        vecpush(lines, &l, 1);
        p = eol + 1;
    }

    if (min_indent == (size_t)-1)
        min_indent = 0;
    if (nd_buf(ctx, out))
        return ND_ENOMEM;
    for (size_t i = 0; i < veclen(lines); i++) {
        struct line l = vecget(lines, i);
        if (i > 0) {
            size_t cut = 0;
            while (cut < min_indent && cut < l.len
                   && (l.text[cut] == ' ' || l.text[cut] == '	'))
                cut++;
            l.text += cut;
            l.len -= cut;
            pstrcats(out, "\n", 1);
        }
        while (l.len
               && (l.text[l.len - 1] == ' ' || l.text[l.len - 1] == '	'))
            l.len--;
        if (l.len)
            pstrcats(out, l.text, l.len);
    }
    return ND_OK;
}

/* Splits cleaned text into keywords and content. */
static int split_body(
    nd_ctx *ctx,
    nd_loc loc,
    const pstring_t *text,
    vec(nd_keyword) keywords,
    pstring_t *content
) {
    pstring_t cursor = *text;
    bool fence = false;
    size_t line = loc.line;

    if (nd_buf(ctx, content))
        return ND_ENOMEM;

    while (pstrlen(&cursor) > 0) {
        const char *base = pstrbuf(&cursor);
        const char *end = base + pstrlen(&cursor);
        const char *eol = line_end(base, end);
        pstring_t l = nd_slice(base, (size_t)(eol - base));
        pstring_t before = cursor;

        pstring_t t = nd_trim(&l);
        bool is_fence = pstrlen(&t) >= 3
            && (memcmp(pstrbuf(&t), "```", 3) == 0
                || memcmp(pstrbuf(&t), "~~~", 3) == 0);
        if (is_fence)
            fence = !fence;

        nd_loc here = { loc.file, line };
        if (!fence && !is_fence
            && nd_extract_keyword_line(ctx, here, &cursor, keywords) == ND_OK) {
            size_t used = pstrlen(&before) - pstrlen(&cursor);
            for (size_t i = 0; i < used; i++)
                line += base[i] == '\n';
            continue;
        }

        pstrcat(content, &l);
        pstrcats(content, "\n", 1);
        size_t used = (size_t)(eol - base) + (eol < end ? 1 : 0);
        cursor = nd_slice(base + used, pstrlen(&cursor) - used);
        line++;
    }

    pstring_t trimmed = nd_trim(content);
    *content = trimmed;
    return ND_OK;
}

int nd_extract_load_keywords(
    nd_ctx *ctx, const char *path, nd_settings *settings
) {
    pstring_t file;
    int rc = nd_extract_read(ctx, path, &file);
    if (rc)
        return rc;

    nd_loc loc = { path, 1 };
    vec(nd_keyword) keywords = vecnew(nd_keyword, ctx->alloc);
    pstring_t content;
    if ((rc = split_body(ctx, loc, &file, keywords, &content)))
        return rc;
    if (!nd_empty(&content))
        nd_warn(ctx, loc, "ignoring non-keyword lines in keywords file");
    apply_keywords(ctx, settings, keywords);
    return ND_OK;
}

/* ------------------------------------------------------------------------ */
/* Whole files                                                               */
/* ------------------------------------------------------------------------ */

int nd_extract_comments(
    nd_ctx *ctx,
    const char *path,
    const pstring_t *source,
    nd_settings *settings,
    vec(nd_comment) out
) {
    const char *base = pstrbuf(source);
    const char *end = base + pstrlen(source);
    const char *pos = base;
    const char *counted = base;
    size_t line = 1;

    while (pos < end) {
        pstring_t rest = nd_slice(pos, (size_t)(end - pos));
        char *open = pstrstr(&rest, PSTR("/**"));
        if (!open)
            break;

        for (; counted < open; counted++)
            line += *counted == '\n';

        /* Three stars, the empty comment and the trailing-doc marker are not
         * documentation comments. */
        if (open + 3 >= end || open[3] == '*' || open[3] == '/'
            || open[3] == '<') {
            pos = open + 3;
            continue;
        }

        pstring_t after_open = nd_slice(open + 3, (size_t)(end - open - 3));
        char *close = pstrstr(&after_open, PSTR("*/"));
        nd_loc loc = { path, line };
        if (!close) {
            nd_warn(ctx, loc, "unterminated documentation comment");
            break;
        }

        pstring_t body = nd_slice(open + 3, (size_t)(close - open - 3));
        pstring_t cleaned, content;
        if (clean_body(ctx, &body, &cleaned))
            return ND_ENOMEM;

        nd_comment comment;
        memset(&comment, 0, sizeof(comment));
        comment.loc = loc;
        comment.keywords = vecnew(nd_keyword, ctx->alloc);
        if (split_body(ctx, loc, &cleaned, comment.keywords, &content))
            return ND_ENOMEM;

        apply_keywords(ctx, settings, comment.keywords);
        comment.settings = *settings;
        comment.content = content;

        bool has_module = false, state_only = true;
        size_t nkw = veclen(comment.keywords);
        for (size_t i = 0; i < nkw; i++) {
            enum nd_keyword_id id = vecptr(comment.keywords, i)->id;
            has_module |= is_module_keyword(id);
            state_only &= is_state_keyword(id);
        }
        state_only = state_only && nkw > 0 && nd_empty(&content);

        pos = close + 2;
        pstring_t block = { 0 };
        if (nd_empty(&content) && nkw == 0) {
            continue; /* empty comment */
        }
        if (!has_module && !state_only) {
            pstring_t tail = nd_slice(pos, (size_t)(end - pos));
            pos += nd_extract_block(&tail, &block);
            comment.decl_block = block;
        }

        if (comment.settings.custom_prototype != ND_PROTO_OFF
            && !nd_empty(&content) && !has_module) {
            pstring_t proto;
            size_t used = nd_extract_block(&content, &proto);
            comment.prototype = proto;
            pstring_t remain = nd_slice(
                pstrbuf(&content) + used, pstrlen(&content) - used
            );
            comment.content = nd_trim(&remain);
        }

        if (comment.settings.custom_prototype == ND_PROTO_ONCE && !state_only
            && !has_module)
            settings->custom_prototype = ND_PROTO_OFF;

        bool only_settings = state_only;
        for (size_t i = 0; only_settings && i < nkw; i++) {
            enum nd_keyword_id id = vecptr(comment.keywords, i)->id;
            only_settings = !(id == ND_KW_GROUP || is_module_keyword(id));
        }
        if (only_settings)
            continue;

        vecpush(out, &comment, 1);
    }
    return ND_OK;
}
