/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "parse.h"

#include <cpolyfill/ctype.h>

/* ------------------------------------------------------------------------ */
/* Small text helpers                                                        */
/* ------------------------------------------------------------------------ */

static bool ident_start(char c) {
    return pf_isalpha((unsigned char)c) || c == '_';
}
static bool ident_char(char c) {
    return pf_isalnum((unsigned char)c) || c == '_';
}

static bool word_is(const char *p, size_t n, const char *word) {
    return strlen(word) == n && memcmp(p, word, n) == 0;
}

static bool starts_word(const pstring_t *s, const char *word) {
    size_t n = strlen(word);
    return pstrlen(s) >= n && memcmp(pstrbuf(s), word, n) == 0
        && (pstrlen(s) == n || !ident_char(pstrbuf(s)[n]));
}

/* Returns the pointer after the literal starting at `p`. */
static const char *skip_literal(const char *p, const char *end) {
    char quote = *p++;
    while (p < end && *p != quote) {
        if (*p == '\\' && p + 1 < end)
            p++;
        p++;
    }
    return p < end ? p + 1 : end;
}

/* Removes comments from `src`; each becomes a single space (line comments
   keep their newline). */
static int remove_comments(nd_ctx *ctx, const pstring_t *src, pstring_t *out) {
    const char *p = pstrbuf(src);
    const char *end = p + pstrlen(src);
    if (nd_buf(ctx, out))
        return ND_ENOMEM;

    while (p < end) {
        if (*p == '"' || *p == '\'') {
            const char *q = skip_literal(p, end);
            pstrcats(out, p, (size_t)(q - p));
            p = q;
        } else if (p[0] == '/' && p + 1 < end && p[1] == '*') {
            const char *q = p + 2;
            while (q + 1 < end && !(q[0] == '*' && q[1] == '/'))
                q++;
            p = q + 1 < end ? q + 2 : end;
            pstrcatc(out, ' ');
        } else if (p[0] == '/' && p + 1 < end && p[1] == '/') {
            while (p < end && *p != '\n')
                p++;
        } else {
            pstrcatc(out, *p++);
        }
    }
    return ND_OK;
}

/* Collapses whitespace runs (and backslash-newlines) into single spaces. */
static int flatten(nd_ctx *ctx, const pstring_t *src, pstring_t *out) {
    const char *p = pstrbuf(src);
    const char *end = p + pstrlen(src);
    if (nd_buf(ctx, out))
        return ND_ENOMEM;

    bool space = false;
    while (p < end) {
        if (*p == '\\' && p + 1 < end && (p[1] == '\n' || p[1] == '\n')) {
            p += (p[1] == '\n' && p + 2 < end && p[2] == '\n') ? 3 : 2;
            space = true;
        } else if (pf_isspace((unsigned char)*p)) {
            space = true;
            p++;
        } else if (*p == '"' || *p == '\'') {
            const char *q = skip_literal(p, end);
            if (space && pstrlen(out))
                pstrcatc(out, ' ');
            space = false;
            pstrcats(out, p, (size_t)(q - p));
            p = q;
        } else {
            if (space && pstrlen(out))
                pstrcatc(out, ' ');
            space = false;
            pstrcatc(out, *p++);
        }
    }
    return ND_OK;
}

/* Index of the bracket matching the one at `open`, or `n` if unbalanced. */
static size_t match_bracket(const char *s, size_t n, size_t open) {
    int depth = 0;
    for (size_t i = open; i < n; i++) {
        if (s[i] == '"' || s[i] == '\'') {
            i = (size_t)(skip_literal(s + i, s + n) - s) - 1;
        } else if (s[i] == '(' || s[i] == '{' || s[i] == '[') {
            depth++;
        } else if (s[i] == ')' || s[i] == '}' || s[i] == ']') {
            if (--depth == 0)
                return i;
        }
    }
    return n;
}

/* Finds the first `c` outside of brackets, or `n`. */
static size_t find_top(const char *s, size_t n, size_t from, char c) {
    for (size_t i = from; i < n; i++) {
        if (s[i] == c)
            return i;
        if (s[i] == '"' || s[i] == '\'')
            i = (size_t)(skip_literal(s + i, s + n) - s) - 1;
        else if (s[i] == '(' || s[i] == '{' || s[i] == '[')
            i = match_bracket(s, n, i);
    }
    return n;
}

/* Splits `s` at top-level `sep`, calling `fn` with each trimmed piece. */
typedef int(piece_fn)(const pstring_t *piece, size_t index, void *user);
static int each_piece(const pstring_t *s, char sep, piece_fn *fn, void *user) {
    const char *p = pstrbuf(s);
    size_t n = pstrlen(s), from = 0, index = 0;
    while (from <= n) {
        size_t to = find_top(p, n, from, sep);
        pstring_t raw = nd_slice(p + from, to - from);
        pstring_t piece = nd_trim(&raw);
        int rc = fn(&piece, index++, user);
        if (rc)
            return rc;
        from = to + 1;
    }
    return ND_OK;
}

/* Slice of the identifier ending right before `end` (skipping spaces). */
static pstring_t ident_before(const char *s, size_t end) {
    while (end && pf_isspace((unsigned char)s[end - 1]))
        end--;
    size_t start = end;
    while (start && ident_char(s[start - 1]))
        start--;
    if (start < end && !ident_start(s[start])) {
        /* identifiers can't start with a digit */
        return nd_slice(s + end, 0);
    }
    return nd_slice(s + start, end - start);
}

/* Trims, removes trailing blanks per line and dedents lines 2... */
static int display(
    nd_ctx *ctx, const pstring_t *src, bool semicolon, pstring_t *out
) {
    pstring_t t = nd_trim(src);
    const char *p = pstrbuf(&t);
    const char *end = p + pstrlen(&t);

    size_t min_indent = (size_t)-1;
    for (const char *l = memchr(p, '\n', (size_t)(end - p)); l && l < end;) {
        const char *s = l + 1;
        size_t indent = 0;
        while (s + indent < end && (s[indent] == ' ' || s[indent] == '	'))
            indent++;
        if (s + indent < end && s[indent] != '\n' && indent < min_indent)
            min_indent = indent;
        l = memchr(s, '\n', (size_t)(end - s));
    }
    if (min_indent == (size_t)-1)
        min_indent = 0;

    if (nd_buf(ctx, out))
        return ND_ENOMEM;
    bool first = true;
    while (p <= end) {
        const char *eol = memchr(p, '\n', (size_t)(end - p));
        if (!eol)
            eol = end;
        const char *s = p;
        size_t len = (size_t)(eol - p);
        if (!first) {
            size_t cut = 0;
            while (cut < min_indent && cut < len
                   && (s[cut] == ' ' || s[cut] == '	'))
                cut++;
            s += cut;
            len -= cut;
            pstrcatc(out, '\n');
        }
        while (len && pf_isspace((unsigned char)s[len - 1]))
            len--;
        nd_cat(out, s, len);
        first = false;
        p = eol + 1;
    }
    if (semicolon && pstrlen(out) && pstrbuf(out)[pstrlen(out) - 1] != ';')
        pstrcatc(out, ';');
    return ND_OK;
}

/* ------------------------------------------------------------------------ */
/* Strip-declaration                                                         */
/* ------------------------------------------------------------------------ */

static bool is_stripped(const nd_settings *settings, const char *p, size_t n) {
    vec(pstring_t) strip = settings->strip;
    if (!strip)
        return false;
    for (size_t i = 0; i < veclen(strip); i++) {
        const pstring_t *w = vecptr(strip, i);
        if (pstrlen(w) == n && memcmp(pstrbuf(w), p, n) == 0)
            return true;
    }
    return false;
}

int nd_parse_strip(
    nd_ctx *ctx,
    const pstring_t *text,
    const nd_settings *settings,
    pstring_t *out
) {
    const char *base = pstrbuf(text);
    const char *p = base;
    const char *end = p + pstrlen(text);
    if (nd_buf(ctx, out))
        return ND_ENOMEM;

    while (p < end) {
        if (*p == '"' || *p == '\'') {
            const char *q = skip_literal(p, end);
            pstrcats(out, p, (size_t)(q - p));
            p = q;
        } else if (ident_start(*p)) {
            const char *q = p;
            while (q < end && ident_char(*q))
                q++;
            if (is_stripped(settings, p, (size_t)(q - p))) {
                const char *r = q;
                while (r < end && pf_isspace((unsigned char)*r))
                    r++;
                if (r < end && *r == '(') {
                    size_t close = match_bracket(
                        base, (size_t)(end - base), (size_t)(r - base)
                    );
                    q = base + close + (close < (size_t)(end - base) ? 1 : 0);
                }
                pstrcatc(out, ' ');
            } else {
                pstrcats(out, p, (size_t)(q - p));
            }
            p = q;
        } else {
            pstrcatc(out, *p++);
        }
    }
    return ND_OK;
}

/* ------------------------------------------------------------------------ */
/* Parameters and members                                                    */
/* ------------------------------------------------------------------------ */

static const char *const type_words[] = {
    "int",      "char",     "short",    "long",  "float", "double",
    "void",     "signed",   "unsigned", "_Bool", "bool",  "const",
    "volatile", "restrict", "_Complex", NULL,
};

static bool is_type_word(const char *p, size_t n) {
    for (int i = 0; type_words[i]; i++)
        if (word_is(p, n, type_words[i]))
            return true;
    return false;
}

/* Splits a flattened declarator `type name[N]` into type and name. If the
   last token is not a plausible name, `name` is empty. */
static void split_declarator(
    const pstring_t *decl, pstring_t *type, pstring_t *name, bool *fnptr
) {
    const char *s = pstrbuf(decl);
    size_t n = pstrlen(decl);
    if (fnptr)
        *fnptr = false;

    /* function pointer: ret (*name)(args) */
    size_t paren = find_top(s, n, 0, '(');
    if (paren < n) {
        size_t i = paren + 1;
        while (i < n && (s[i] == ' ' || s[i] == '*'))
            i++;
        if (i > paren + 1) {
            size_t j = i;
            while (j < n && ident_char(s[j]))
                j++;
            if (j > i && j < n && s[j] == ')'
                && memchr(s + paren, '*', i - paren)) {
                *name = nd_slice(s + i, j - i);
                *type = *decl;
                if (fnptr)
                    *fnptr = true;
                return;
            }
        }
    }

    /* trailing array suffixes belong to the declarator */
    size_t end = n;
    size_t suffix = n;
    while (end && s[end - 1] == ']') {
        size_t open = end - 1;
        while (open && s[open] != '[')
            open--;
        suffix = open;
        end = open;
        while (end && s[end - 1] == ' ')
            end--;
    }

    pstring_t id = ident_before(s, end);
    size_t id_start = (size_t)(pstrbuf(&id) - s);
    size_t before = id_start;
    while (before && s[before - 1] == ' ')
        before--;

    bool is_name = pstrlen(&id) > 0 && before > 0
        && !is_type_word(pstrbuf(&id), pstrlen(&id));
    if (is_name) {
        pstring_t prev = ident_before(s, before);
        if (pstrlen(&prev) > 0
            && (word_is(pstrbuf(&prev), pstrlen(&prev), "struct")
                || word_is(pstrbuf(&prev), pstrlen(&prev), "union")
                || word_is(pstrbuf(&prev), pstrlen(&prev), "enum")))
            is_name = false;
    }

    if (!is_name) {
        *type = *decl;
        *name = nd_slice(s + n, 0);
        return;
    }
    *name = id;
    *type = nd_slice(s, before); /* array suffix re-added by the caller */
    (void)suffix;
}

static int make_type(
    nd_ctx *ctx,
    const pstring_t *decl,
    const pstring_t *type,
    const pstring_t *name,
    pstring_t *out
) {
    /* `char *argv[]` -> `char *[]`: base type plus the array suffix. */
    if (nd_empty(name) || type == decl || pstrbuf(type) == pstrbuf(decl)) {
        if (pstrlen(type) == pstrlen(decl) || nd_empty(name))
            return nd_dup(ctx, out, type);
    }
    const char *s = pstrbuf(decl);
    size_t n = pstrlen(decl);
    size_t name_end = (size_t)(pstrbuf(name) - s) + pstrlen(name);
    if (nd_buf(ctx, out))
        return ND_ENOMEM;
    pstrcat(out, type);
    if (name_end < n) {
        pstring_t suffix = nd_slice(s + name_end, n - name_end);
        pstring_t t = nd_trim(&suffix);
        pstrcat(out, &t);
    }
    return ND_OK;
}

struct param_ctx {
    nd_ctx *ctx;
    vec(nd_param) out;
    size_t count;
    pstring_t first;
};

static int param_piece(const pstring_t *piece, size_t index, void *user) {
    struct param_ctx *pc = user;
    (void)index;
    if (nd_empty(piece))
        return ND_OK;
    pc->count++;
    if (pc->count == 1)
        pc->first = *piece;

    nd_param param;
    memset(&param, 0, sizeof(param));
    if (nd_eq(piece, "...")) {
        param.variadic = true;
        param.type = *piece;
        param.decl = *piece;
        vecpush(pc->out, &param, 1);
        return ND_OK;
    }

    pstring_t flat, type, name;
    if (flatten(pc->ctx, piece, &flat))
        return ND_ENOMEM;
    split_declarator(&flat, &type, &name, NULL);
    param.decl = flat;
    param.name = name;
    if (make_type(pc->ctx, &flat, &type, &name, &param.type))
        return ND_ENOMEM;
    vecpush(pc->out, &param, 1);
    return ND_OK;
}

int nd_parse_params(
    nd_ctx *ctx, nd_loc loc, const pstring_t *list, vec(nd_param) out
) {
    (void)loc;
    pstring_t t = nd_trim(list);
    if (nd_empty(&t) || nd_eq(&t, "void"))
        return ND_OK;
    struct param_ctx pc = { ctx, out, 0, { 0 } };
    return each_piece(&t, ',', param_piece, &pc);
}

struct member_ctx {
    nd_ctx *ctx;
    vec(nd_member) out;
    bool is_enum;
    pstring_t base_type; /* type shared by `int a, b;` */
};

static int member_piece(const pstring_t *piece, size_t index, void *user) {
    struct member_ctx *mc = user;
    if (nd_empty(piece))
        return ND_OK;

    nd_member m;
    memset(&m, 0, sizeof(m));
    pstring_t flat;
    if (flatten(mc->ctx, piece, &flat))
        return ND_ENOMEM;
    m.decl = flat;

    if (mc->is_enum) {
        const char *s = pstrbuf(&flat);
        size_t n = pstrlen(&flat);
        size_t eq = find_top(s, n, 0, '=');
        pstring_t left = nd_slice(s, eq);
        pstring_t lt = nd_trim(&left);
        m.name = lt;
        if (eq < n) {
            pstring_t right = nd_slice(s + eq + 1, n - eq - 1);
            m.value = nd_trim(&right);
        }
        vecpush(mc->out, &m, 1);
        return ND_OK;
    }

    /* struct/union: `int a, b;` is split on commas by the caller */
    const char *s = pstrbuf(&flat);
    size_t n = pstrlen(&flat);
    size_t colon = find_top(s, n, 0, ':'); /* bit-field */
    pstring_t decl = nd_slice(s, colon);
    decl = nd_trim(&decl);

    pstring_t type, name;
    if (index == 0 || nd_empty(&mc->base_type)) {
        split_declarator(&decl, &type, &name, NULL);
        if (index == 0)
            mc->base_type = type;
        if (make_type(mc->ctx, &decl, &type, &name, &m.type))
            return ND_ENOMEM;
        m.name = name;
    } else {
        /* `char a, *b;`: shared base type plus this declarator's pointers */
        pstring_t id = ident_before(pstrbuf(&decl), pstrlen(&decl));
        m.name = id;
        size_t stars = 0;
        while (
            stars < pstrlen(&decl)
            && (pstrbuf(&decl)[stars] == '*' || pstrbuf(&decl)[stars] == ' '))
            stars++;
        pstring_t base = mc->base_type;
        size_t bl = pstrlen(&base);
        while (
            bl
            && (pstrbuf(&base)[bl - 1] == '*' || pstrbuf(&base)[bl - 1] == ' '))
            bl--;
        if (nd_buf(mc->ctx, &m.type))
            return ND_ENOMEM;
        nd_cat(&m.type, pstrbuf(&base), bl);
        if (stars) {
            pstrcatc(&m.type, ' ');
            pstring_t sp = nd_slice(pstrbuf(&decl), stars);
            sp = nd_trim(&sp);
            pstrcat(&m.type, &sp);
        }
    }
    vecpush(mc->out, &m, 1);
    return ND_OK;
}

struct stmt_ctx {
    struct member_ctx *mc;
    nd_ctx *ctx;
};

static int member_stmt(const pstring_t *stmt, size_t index, void *user) {
    struct stmt_ctx *sc = user;
    (void)index;
    if (nd_empty(stmt))
        return ND_OK;
    sc->mc->base_type = (pstring_t) { 0 };
    pstring_t flat;
    if (flatten(sc->ctx, stmt, &flat))
        return ND_ENOMEM;
    /* a comma at depth 0 separates declarators sharing the base type */
    return each_piece(&flat, ',', member_piece, sc->mc);
}

int nd_parse_members(
    nd_ctx *ctx,
    nd_loc loc,
    const pstring_t *body,
    bool is_enum,
    vec(nd_member) out
) {
    (void)loc;
    struct member_ctx mc = { ctx, out, is_enum, { 0 } };
    if (is_enum)
        return each_piece(body, ',', member_piece, &mc);
    struct stmt_ctx sc = { &mc, ctx };
    return each_piece(body, ';', member_stmt, &sc);
}

/* ------------------------------------------------------------------------ */
/* Declarations                                                              */
/* ------------------------------------------------------------------------ */

static int init_decl(nd_ctx *ctx, nd_loc loc, nd_decl *d) {
    memset(d, 0, sizeof(*d));
    d->loc = loc;
    d->params = vecnew(nd_param, ctx->alloc);
    d->members = vecnew(nd_member, ctx->alloc);
    return d->params && d->members ? ND_OK : ND_ENOMEM;
}

static int parse_macro(
    nd_ctx *ctx,
    nd_loc loc,
    const pstring_t *stmt,
    const nd_settings *settings,
    nd_decl *d
) {
    pstring_t flat;
    if (flatten(ctx, stmt, &flat))
        return ND_ENOMEM;
    const char *s = pstrbuf(&flat);
    size_t n = pstrlen(&flat);

    size_t i = 1; /* after '#' */
    while (i < n && s[i] == ' ')
        i++;
    if (n - i < 6 || memcmp(s + i, "define", 6) != 0) {
        nd_warn(ctx, loc, "unsupported preprocessor directive");
        return ND_EPARSE;
    }
    i += 6;
    while (i < n && s[i] == ' ')
        i++;
    size_t name_start = i;
    while (i < n && ident_char(s[i]))
        i++;
    if (i == name_start) {
        nd_warn(ctx, loc, "#define without a name");
        return ND_EPARSE;
    }
    d->name = nd_slice(s + name_start, i - name_start);

    if (i < n && s[i] == '(') {
        size_t close = match_bracket(s, n, i);
        if (close >= n) {
            nd_warn(
                ctx,
                loc,
                "unbalanced parentheses in macro '%.*s'",
                (int)pstrlen(&d->name),
                pstrbuf(&d->name)
            );
            return ND_EPARSE;
        }
        d->kind = ND_DECL_MACRO_FUNC;
        pstring_t inner = nd_slice(s + i + 1, close - i - 1);
        pstring_t list = nd_trim(&inner);
        d->target = list;

        struct param_ctx pc = { ctx, d->params, 0, { 0 } };
        pstring_t t = list;
        if (!nd_empty(&t)) {
            /* macro parameters are bare names, never types */
            const char *p = pstrbuf(&t);
            size_t pn = pstrlen(&t), from = 0;
            while (from <= pn) {
                size_t to = from;
                while (to < pn && p[to] != ',')
                    to++;
                pstring_t raw = nd_slice(p + from, to - from);
                pstring_t name = nd_trim(&raw);
                if (!nd_empty(&name)) {
                    nd_param param;
                    memset(&param, 0, sizeof(param));
                    param.name = name;
                    param.decl = name;
                    param.variadic = nd_eq(&name, "...");
                    vecpush(d->params, &param, 1);
                }
                from = to + 1;
            }
        }
        (void)pc;
        (void)settings;

        pstring_t txt;
        if (nd_buf(ctx, &txt))
            return ND_ENOMEM;
        nd_printf(&txt, "#define %P(%P)", &d->name, &list);
        d->text = txt;
    } else {
        d->kind = ND_DECL_MACRO;
        d->text = flat;
    }
    return ND_OK;
}

static int parse_tag(
    nd_ctx *ctx,
    nd_loc loc,
    const pstring_t *flat,
    bool typedefd,
    const nd_settings *settings,
    nd_decl *d
) {
    (void)settings;
    const char *s = pstrbuf(flat);
    size_t n = pstrlen(flat);
    size_t i = 0;
    if (typedefd)
        i = 8; /* "typedef " */

    size_t kw = i;
    while (i < n && ident_char(s[i]))
        i++;
    if (word_is(s + kw, i - kw, "struct"))
        d->kind = ND_DECL_STRUCT;
    else if (word_is(s + kw, i - kw, "union"))
        d->kind = ND_DECL_UNION;
    else
        d->kind = ND_DECL_ENUM;

    while (i < n && s[i] == ' ')
        i++;
    size_t tag_start = i;
    while (i < n && ident_char(s[i]))
        i++;
    pstring_t tag = nd_slice(s + tag_start, i - tag_start);

    size_t open = find_top(s, n, i, '{');
    size_t close = open < n ? match_bracket(s, n, open) : n;
    if (open < n && close >= n) {
        nd_warn(ctx, loc, "unbalanced braces in declaration");
        return ND_EPARSE;
    }

    pstring_t trailer = nd_slice(
        s + (close < n ? close + 1 : n), close < n ? n - close - 1 : 0
    );
    pstring_t tail = nd_trim(&trailer);

    if (open < n) {
        pstring_t body = nd_slice(s + open + 1, close - open - 1);
        if (nd_parse_members(
                ctx, loc, &body, d->kind == ND_DECL_ENUM, d->members
            ))
            return ND_ENOMEM;
    }

    d->target = tag;
    d->name = tag;
    if (typedefd) {
        /* `} name` or `} *name`: the typedef name wins over the tag */
        pstring_t id = ident_before(pstrbuf(&tail), pstrlen(&tail));
        if (open >= n) {
            /* typedef struct tag name; */
            id = ident_before(s, n);
            d->kind = ND_DECL_TYPEDEF;
            d->target = nd_slice(s + 8, (size_t)(pstrbuf(&id) - s) - 8);
            d->target = nd_trim(&d->target);
        }
        if (!nd_empty(&id))
            d->name = id;
        else if (nd_empty(&tag))
            nd_warn(ctx, loc, "typedef without a name");
    }
    return ND_OK;
}

static int parse_function_like(
    nd_ctx *ctx,
    nd_loc loc,
    const pstring_t *flat,
    const nd_settings *settings,
    bool typedefd,
    nd_decl *d
) {
    const char *s = pstrbuf(flat);
    size_t n = pstrlen(flat);

    /* drop a function body */
    size_t body = find_top(s, n, 0, '{');
    n = body;

    size_t first = n, last_open = n, last_close = n;
    int groups = 0;
    for (size_t i = 0; i < n;) {
        size_t p = find_top(s, n, i, '(');
        if (p >= n)
            break;
        size_t c = match_bracket(s, n, p);
        if (c >= n) {
            nd_warn(ctx, loc, "unbalanced parentheses in declaration");
            return ND_EPARSE;
        }
        if (groups == 0)
            first = p;
        groups++;
        last_open = p;
        last_close = c;
        i = c + 1;
    }
    if (groups == 0) {
        nd_warn(ctx, loc, "expected a function declaration");
        return ND_EPARSE;
    }

    if (typedefd) {
        /* typedef ret (*name)(args): name lives in the first group */
        size_t c0 = match_bracket(s, n, first);
        size_t i = first + 1;
        while (i < c0 && (s[i] == ' ' || s[i] == '*'))
            i++;
        size_t j = i;
        while (j < c0 && ident_char(s[j]))
            j++;
        d->kind = ND_DECL_TYPEDEF;
        d->name = nd_slice(s + i, j - i);
        pstring_t ret = nd_slice(s + 8, first > 8 ? first - 8 : 0);
        d->return_type = nd_trim(&ret);
        pstring_t list = nd_slice(
            s + last_open + 1, last_close - last_open - 1
        );
        d->target = nd_slice(s + 8, n - 8);
        if (groups < 2 || nd_empty(&d->name))
            nd_warn(
                ctx,
                loc,
                "typedef is not a function pointer; expected 'ret "
                "(*name)(args)'"
            );
        return nd_parse_params(ctx, loc, &list, d->params);
    }

    if (groups > 1 && !settings->macro_generics)
        nd_warn(
            ctx,
            loc,
            "unexpected parentheses before the parameter list "
            "(generic types need Enable-macro-generics)"
        );

    pstring_t name = ident_before(s, last_open);
    if (nd_empty(&name)) {
        nd_warn(ctx, loc, "cannot find the function name");
        return ND_EPARSE;
    }
    d->kind = ND_DECL_FUNCTION;
    d->name = name;
    pstring_t ret = nd_slice(s, (size_t)(pstrbuf(&name) - s));
    d->return_type = nd_trim(&ret);
    pstring_t list = nd_slice(s + last_open + 1, last_close - last_open - 1);
    return nd_parse_params(ctx, loc, &list, d->params);
}

int nd_parse_decl(
    nd_ctx *ctx,
    nd_loc loc,
    const pstring_t *text,
    const nd_settings *settings,
    nd_decl *out
) {
    nd_decl *d = out;
    if (init_decl(ctx, loc, d))
        return ND_ENOMEM;

    pstring_t t = nd_trim(text);
    if (nd_empty(&t))
        return ND_EPARSE;

    if (pstrbuf(&t)[0] == '#')
        return parse_macro(ctx, loc, &t, settings, d);

    pstring_t stripped, flat;
    if (nd_parse_strip(ctx, &t, settings, &stripped)
        || flatten(ctx, &stripped, &flat))
        return ND_ENOMEM;

    const char *s = pstrbuf(&flat);
    size_t n = pstrlen(&flat);
    bool typedefd = starts_word(&flat, "typedef");

    /* display text: original layout minus stripped macros, no body */
    size_t brace = find_top(pstrbuf(&stripped), pstrlen(&stripped), 0, '{');
    bool is_tagged;
    {
        pstring_t rest = typedefd ? nd_slice(s + 7, n - 7) : flat;
        rest = nd_trim(&rest);
        is_tagged = starts_word(&rest, "struct") || starts_word(&rest, "union")
            || starts_word(&rest, "enum");
        if (is_tagged) {
            /* `struct foo bar(...)` returns a struct: a function, not a tag */
            const char *r = pstrbuf(&rest);
            size_t rn = pstrlen(&rest);
            size_t b = find_top(r, rn, 0, '{');
            size_t p = find_top(r, rn, 0, '(');
            is_tagged = b < rn || p >= rn;
        }
    }

    pstring_t shown = stripped;
    if (!is_tagged && brace < pstrlen(&stripped))
        shown = nd_slice(pstrbuf(&stripped), brace);

    int rc;
    if (is_tagged)
        rc = parse_tag(ctx, loc, &flat, typedefd, settings, d);
    else if (typedefd && find_top(s, n, 0, '(') < n)
        rc = parse_function_like(ctx, loc, &flat, settings, true, d);
    else if (typedefd) {
        /* typedef type name[N]; */
        pstring_t decl = nd_slice(s + 8, n - 8);
        decl = nd_trim(&decl);
        pstring_t type, name;
        split_declarator(&decl, &type, &name, NULL);
        d->kind = ND_DECL_TYPEDEF;
        d->name = name;
        d->target = type;
        if (nd_empty(&name)) {
            nd_warn(ctx, loc, "typedef without a name");
            rc = ND_EPARSE;
        } else {
            rc = ND_OK;
        }
    } else if (
        find_top(s, n, 0, '(') < n
        && find_top(s, n, 0, '=') > find_top(s, n, 0, '(')
    ) {
        rc = parse_function_like(ctx, loc, &flat, settings, false, d);
    } else {
        /* variable: `extern int x;` or `int x[3] = {...};` */
        size_t eq = find_top(s, n, 0, '=');
        pstring_t decl = nd_slice(s, eq);
        decl = nd_trim(&decl);
        pstring_t type, name;
        split_declarator(&decl, &type, &name, NULL);
        d->kind = ND_DECL_VARIABLE;
        d->name = name;
        d->return_type = type;
        if (nd_empty(&name)) {
            nd_warn(
                ctx,
                loc,
                "cannot parse declaration '%.*s'",
                (int)(n > 60 ? 60 : n),
                s
            );
            rc = ND_EPARSE;
        } else {
            rc = ND_OK;
        }
        if (eq < n)
            shown = nd_slice(
                pstrbuf(&stripped),
                find_top(pstrbuf(&stripped), pstrlen(&stripped), 0, '=')
            );
    }
    if (rc)
        return rc;

    if (display(ctx, &shown, true, &d->text))
        return ND_ENOMEM;
    return ND_OK;
}

/* ------------------------------------------------------------------------ */
/* Blocks                                                                    */
/* ------------------------------------------------------------------------ */

/* Splits a cleaned block into statements. */
static int split_statements(
    nd_ctx *ctx, const pstring_t *block, vec(pstring_t) out
) {
    (void)ctx;
    const char *s = pstrbuf(block);
    size_t n = pstrlen(block);
    size_t i = 0;

    while (i < n) {
        while (i < n && pf_isspace((unsigned char)s[i]))
            i++;
        if (i >= n)
            break;
        size_t start = i;

        if (s[i] == '#') {
            while (i < n && s[i] != '\n') {
                if (s[i] == '\\' && i + 1 < n)
                    i++;
                i++;
            }
            pstring_t stmt = nd_slice(s + start, i - start);
            if (n - start > 7 && memcmp(s + start, "#define", 7) == 0) {
                vecpush(out, &stmt, 1);
            }
            continue;
        }

        size_t last_sig = i; /* last non-blank char before a brace */
        for (; i < n; i++) {
            char c = s[i];
            if (c == '"' || c == '\'') {
                i = (size_t)(skip_literal(s + i, s + n) - s) - 1;
            } else if (c == '(' || c == '[') {
                i = match_bracket(s, n, i);
                if (i >= n)
                    break;
                last_sig = i;
            } else if (c == '{') {
                size_t close = match_bracket(s, n, i);
                bool body = s[last_sig] == ')';
                i = close;
                if (i >= n)
                    break;
                if (body) {
                    i++;
                    break;
                }
                last_sig = i;
            } else if (c == ';') {
                break;
            } else if (!pf_isspace((unsigned char)c)) {
                last_sig = i;
            }
        }
        if (i > n)
            i = n;
        pstring_t stmt = nd_slice(s + start, i - start);
        pstring_t tr = nd_trim(&stmt);
        if (!nd_empty(&tr))
            vecpush(out, &tr, 1);
        if (i < n && s[i] == ';')
            i++;
    }
    return ND_OK;
}

int nd_parse_block(
    nd_ctx *ctx,
    nd_loc loc,
    const pstring_t *block,
    const nd_settings *settings,
    vec(nd_decl) out
) {
    pstring_t cleaned;
    if (remove_comments(ctx, block, &cleaned))
        return ND_ENOMEM;

    vec(pstring_t) stmts = vecnew(pstring_t, ctx->alloc);
    if (!stmts || split_statements(ctx, &cleaned, stmts))
        return ND_ENOMEM;

    int count = 0;
    size_t total = veclen(stmts);
    for (size_t i = 0; i < total; i++) {
        if (i > 0 && !settings->decl_variants) {
            nd_warn(
                ctx,
                loc,
                "ignoring %zu extra declaration(s); use "
                "Enable-declaration-variants to document variants",
                total - 1
            );
            break;
        }
        pstring_t stmt = vecget(stmts, i);
        nd_decl d;
        if (nd_parse_decl(ctx, loc, &stmt, settings, &d) == ND_OK) {
            vecpush(out, &d, 1);
            count++;
        }
    }
    return count;
}
