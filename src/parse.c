/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "parse.h"

#include "scan.h"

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

/* If only blanks follow the last newline of `out`, returns where they start,
   otherwise (size_t)-1. */
static size_t blank_line_start(const pstring_t *out) {
    size_t i = pstrlen(out);
    while (i && (pstrbuf(out)[i - 1] == ' ' || pstrbuf(out)[i - 1] == '\t'))
        i--;
    return i == 0 || pstrbuf(out)[i - 1] == '\n' ? i : (size_t)-1;
}

/* Removes comments from `src`. Lines that hold nothing else are dropped, other
   block comments become a single space. */
static int remove_comments(nd_ctx *ctx, const pstring_t *src, pstring_t *out) {
    const char *p = pstrbuf(src);
    const char *end = p + pstrlen(src);
    if (nd_buf(ctx, out))
        return ND_ENOMEM;

    while (p < end) {
        const char *q = nd_skip_opaque(p, end);
        if (q == p) {
            pstrcatc(out, *p++);
            continue;
        }
        if (*p != '/') {
            nd_cat(out, p, (size_t)(q - p)); /* literal */
            p = q;
            continue;
        }

        size_t start = blank_line_start(out);
        const char *rest = q;
        while (rest < end && (*rest == ' ' || *rest == '\t'))
            rest++;
        if (start != (size_t)-1 && rest < end && *rest == '\n') {
            pstrcut(out, 0, start);
            p = rest + 1;
        } else {
            size_t len = pstrlen(out);
            if (p[1] == '*' && len && !pf_isspace(pstrbuf(out)[len - 1]))
                pstrcatc(out, ' ');
            p = q;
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
        if (*p == '\\' && p + 1 < end && p[1] == '\n') {
            p += 2;
            space = true;
        } else if (pf_isspace((unsigned char)*p)) {
            space = true;
            p++;
        } else if (*p == '"' || *p == '\'') {
            const char *q = nd_skip_literal(p, end);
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
        size_t after = (size_t)(nd_skip_opaque(s + i, s + n) - s);
        if (after != i) {
            i = after - 1;
        } else if (s[i] == '(' || s[i] == '{' || s[i] == '[') {
            depth++;
        } else if (s[i] == ')' || s[i] == '}' || s[i] == ']') {
            if (--depth == 0)
                return i;
        }
    }
    return n;
}

/* Finds the first `c` outside of brackets, literals and comments, or `n`. */
static size_t find_top(const char *s, size_t n, size_t from, char c) {
    for (size_t i = from; i < n; i++) {
        if (s[i] == c)
            return i;
        size_t after = (size_t)(nd_skip_opaque(s + i, s + n) - s);
        if (after != i)
            i = after - 1;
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

/* Dedented copy of a declaration, ending with a semicolon. */
static int display(nd_ctx *ctx, const pstring_t *src, pstring_t *out) {
    pstring_t t = nd_trim(src);
    if (nd_dedent(ctx, &t, out))
        return ND_ENOMEM;
    if (pstrlen(out) && pstrbuf(out)[pstrlen(out) - 1] != ';')
        pstrcatc(out, ';');
    return ND_OK;
}

/* ------------------------------------------------------------------------ */
/* Strip-declaration                                                         */
/* ------------------------------------------------------------------------ */

typedef bool(word_fn)(const nd_settings *settings, const char *p, size_t n);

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

/* Compiler extensions that take arguments, but say nothing about the type. */
static bool is_attribute(const nd_settings *settings, const char *p, size_t n) {
    static const char *const words[] = {
        "__attribute__", "__attribute", "__declspec", "__asm__",
        "__asm",         "asm",         "_Alignas",   "alignas",
    };
    (void)settings;
    for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); i++) {
        if (word_is(p, n, words[i]))
            return true;
    }
    return false;
}

/* Copies `text` without the words accepted by `match` and their arguments. */
static int remove_words(
    nd_ctx *ctx,
    const pstring_t *text,
    word_fn *match,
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
            const char *q = nd_skip_literal(p, end);
            pstrcats(out, p, (size_t)(q - p));
            p = q;
        } else if (ident_start(*p)) {
            const char *q = p;
            while (q < end && ident_char(*q))
                q++;
            if (match(settings, p, (size_t)(q - p))) {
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

int nd_parse_strip(
    nd_ctx *ctx,
    const pstring_t *text,
    const nd_settings *settings,
    pstring_t *out
) {
    return remove_words(ctx, text, is_stripped, settings, out);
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

/* Finds the name in `ret (*name)(args)`. */
static bool function_pointer_name(const pstring_t *decl, pstring_t *name) {
    const char *s = pstrbuf(decl);
    size_t n = pstrlen(decl);
    size_t start = find_top(s, n, 0, '(') + 1;
    bool pointer = false;
    while (start < n && (s[start] == ' ' || s[start] == '*'))
        pointer |= s[start++] == '*';
    size_t end = start;
    while (end < n && ident_char(s[end]))
        end++;
    if (!pointer || end == start || end >= n || s[end] != ')')
        return false;
    *name = nd_slice(s + start, end - start);
    return true;
}

/* Finds the name in `type name[N]`. Fails if the last identifier belongs to
   the type, as in `unsigned int` or `struct foo`. */
static bool declarator_name(const pstring_t *decl, pstring_t *name) {
    const char *s = pstrbuf(decl);
    size_t end = pstrlen(decl);
    while (end && s[end - 1] == ']') {
        while (end && s[end - 1] != '[')
            end--;
        end -= end > 0;
        while (end && s[end - 1] == ' ')
            end--;
    }

    pstring_t id = ident_before(s, end);
    pstring_t type = nd_slice(s, (size_t)(pstrbuf(&id) - s));
    type = nd_trim(&type);
    if (nd_empty(&id) || nd_empty(&type)
        || is_type_word(pstrbuf(&id), pstrlen(&id)))
        return false;

    pstring_t prev = ident_before(pstrbuf(&type), pstrlen(&type));
    if (nd_eq(&prev, "struct") || nd_eq(&prev, "union") || nd_eq(&prev, "enum"))
        return false;
    *name = id;
    return true;
}

/* Splits a flattened declarator into its name and type:

       char *argv[]        -> argv, char *[]
       int (*cb)(int)      -> cb,   the whole declarator
       unsigned int        -> (empty), unsigned int

   `base`, if not NULL, receives the type in front of the name. */
static int split_declarator(
    nd_ctx *ctx,
    const pstring_t *decl,
    pstring_t *name,
    pstring_t *type,
    pstring_t *base
) {
    *name = (pstring_t) { 0 };
    *type = *decl;
    if (base)
        *base = *decl;
    if (function_pointer_name(decl, name) || !declarator_name(decl, name))
        return ND_OK;

    const char *s = pstrbuf(decl);
    const char *after = pstrbuf(name) + pstrlen(name);
    pstring_t front = nd_slice(s, (size_t)(pstrbuf(name) - s));
    pstring_t suffix = nd_slice(after, (size_t)(s + pstrlen(decl) - after));
    front = nd_trim(&front);
    suffix = nd_trim(&suffix);
    if (base)
        *base = front;
    if (nd_buf(ctx, type))
        return ND_ENOMEM;
    pstrcat(type, &front);
    pstrcat(type, &suffix);
    return ND_OK;
}

struct param_ctx {
    nd_ctx *ctx;
    vec(nd_param) out;
};

static int param_piece(const pstring_t *piece, size_t index, void *user) {
    struct param_ctx *pc = user;
    (void)index;
    if (nd_empty(piece))
        return ND_OK;

    nd_param param;
    memset(&param, 0, sizeof(param));
    if (nd_eq(piece, "...")) {
        param.variadic = true;
        param.type = *piece;
        param.decl = *piece;
    } else if (
        flatten(pc->ctx, piece, &param.decl)
        || split_declarator(
            pc->ctx, &param.decl, &param.name, &param.type, NULL
        )
    ) {
        return ND_ENOMEM;
    }
    vecpush(pc->out, &param, 1);
    return ND_OK;
}

/* Macro parameters are bare names, never types. */
static int macro_param_piece(const pstring_t *piece, size_t index, void *user) {
    struct param_ctx *pc = user;
    (void)index;
    if (nd_empty(piece))
        return ND_OK;

    nd_param param;
    memset(&param, 0, sizeof(param));
    param.name = *piece;
    param.decl = *piece;
    param.variadic = nd_eq(piece, "...");
    vecpush(pc->out, &param, 1);
    return ND_OK;
}

int nd_parse_params(nd_ctx *ctx, const pstring_t *list, vec(nd_param) out) {
    pstring_t t = nd_trim(list);
    if (nd_empty(&t) || nd_eq(&t, "void"))
        return ND_OK;
    struct param_ctx pc = { ctx, out };
    return each_piece(&t, ',', param_piece, &pc);
}

struct member_ctx {
    nd_ctx *ctx;
    vec(nd_member) out;
    size_t statement;
    pstring_t base_type; /* type shared by `int a, *b;` */
};

static int enumerator_piece(const pstring_t *piece, size_t index, void *user) {
    struct member_ctx *mc = user;
    (void)index;
    if (nd_empty(piece))
        return ND_OK;

    nd_member m;
    memset(&m, 0, sizeof(m));
    if (flatten(mc->ctx, piece, &m.decl))
        return ND_ENOMEM;
    const char *s = pstrbuf(&m.decl);
    size_t n = pstrlen(&m.decl);
    size_t eq = find_top(s, n, 0, '=');
    pstring_t name = nd_slice(s, eq);
    m.name = nd_trim(&name);
    if (eq < n) {
        pstring_t value = nd_slice(s + eq + 1, n - eq - 1);
        m.value = nd_trim(&value);
    }
    m.statement = mc->statement++;
    vecpush(mc->out, &m, 1);
    return ND_OK;
}

static int member_piece(const pstring_t *piece, size_t index, void *user) {
    struct member_ctx *mc = user;
    if (nd_empty(piece))
        return ND_OK;

    nd_member m;
    memset(&m, 0, sizeof(m));
    m.decl = *piece;
    m.statement = mc->statement;

    const char *s = pstrbuf(piece);
    pstring_t decl = nd_slice(s, find_top(s, pstrlen(piece), 0, ':'));
    decl = nd_trim(&decl); /* without the bit-field width */

    if (index > 0) {
        /* `*b` of `char a, *b;` becomes `char *b` */
        pstring_t full;
        if (nd_buf(mc->ctx, &full))
            return ND_ENOMEM;
        nd_printf(&full, "%P %P", &mc->base_type, &decl);
        decl = full;
    }

    pstring_t base;
    if (split_declarator(mc->ctx, &decl, &m.name, &m.type, &base))
        return ND_ENOMEM;
    if (index == 0) {
        pstrrstrip(&base, " *");
        mc->base_type = base;
    }
    vecpush(mc->out, &m, 1);
    return ND_OK;
}

static int member_stmt(const pstring_t *stmt, size_t index, void *user) {
    struct member_ctx *mc = user;
    (void)index;
    if (nd_empty(stmt))
        return ND_OK;
    pstring_t flat;
    if (flatten(mc->ctx, stmt, &flat))
        return ND_ENOMEM;
    /* a comma at depth 0 separates declarators sharing the base type */
    int rc = each_piece(&flat, ',', member_piece, mc);
    mc->statement++;
    return rc;
}

int nd_parse_members(
    nd_ctx *ctx, const pstring_t *body, bool is_enum, vec(nd_member) out
) {
    struct member_ctx mc = { ctx, out, 0, { 0 } };
    return is_enum ? each_piece(body, ',', enumerator_piece, &mc)
                   : each_piece(body, ';', member_stmt, &mc);
}

static int add_member_doc(
    nd_ctx *ctx, vec(nd_member) members, size_t statement, const pstring_t *body
) {
    pstring_t text;
    if (nd_comment_text(ctx, body, &text))
        return ND_ENOMEM;
    pstring_t doc = nd_trim(&text);
    if (nd_empty(&doc))
        return ND_OK;

    for (size_t i = 0; i < veclen(members); i++) {
        nd_member *m = vecptr(members, i);
        if (m->statement != statement)
            continue;
        if (nd_empty(&m->doc)) {
            m->doc = doc;
            continue;
        }
        pstring_t joined;
        if (nd_buf(ctx, &joined))
            return ND_ENOMEM;
        nd_printf(&joined, "%P\n\n%P", &m->doc, &doc);
        m->doc = joined;
    }
    return ND_OK;
}

/* Attaches the doc comments inside of the braces of `text`, the declaration
   with its comments, to the parsed members. A comment opened with slash, two
   stars and `<` describes the member before it, others the one after it. */
static int attach_member_docs(
    nd_ctx *ctx, const pstring_t *text, bool is_enum, vec(nd_member) members
) {
    const char *s = pstrbuf(text);
    size_t n = pstrlen(text);
    size_t open = find_top(s, n, 0, '{');
    const char *end = s + match_bracket(s, n, open);
    const char *p = s + open + 1;

    size_t statement = 0;
    bool started = false; /* something of `statement` was already seen */
    while (p < end) {
        const char *q = nd_skip_opaque(p, end);
        if (q - p >= 5 && memcmp(p, "/**", 3) == 0 && p[3] != '*') {
            bool trailing = p[3] == '<';
            const char *from = p + (trailing ? 4 : 3);
            pstring_t body = nd_slice(from, (size_t)(q - 2 - from));
            size_t target = statement - (trailing && !started && statement);
            if (add_member_doc(ctx, members, target, &body))
                return ND_ENOMEM;
        } else if (q != p) {
            started |= *p != '/';
        } else if (*p == (is_enum ? ',' : ';')) {
            statement += started;
            started = false;
        } else if (*p == '(' || *p == '{' || *p == '[') {
            q = s + match_bracket(s, n, (size_t)(p - s));
            started = true;
        } else {
            started |= !pf_isspace((unsigned char)*p);
        }
        p = q == p ? p + 1 : q;
    }
    return ND_OK;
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
    nd_ctx *ctx, nd_loc loc, const pstring_t *stmt, nd_decl *d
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

        struct param_ctx pc = { ctx, d->params };
        each_piece(&list, ',', macro_param_piece, &pc);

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
    nd_ctx *ctx, nd_loc loc, const pstring_t *flat, bool typedefd, nd_decl *d
) {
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
        if (nd_parse_members(ctx, &body, d->kind == ND_DECL_ENUM, d->members))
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
        return nd_parse_params(ctx, &list, d->params);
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
    return nd_parse_params(ctx, &list, d->params);
}

/* typedef type name[N]; */
static int parse_alias(
    nd_ctx *ctx, nd_loc loc, const pstring_t *flat, nd_decl *d
) {
    pstring_t decl = nd_slice(pstrbuf(flat) + 7, pstrlen(flat) - 7);
    decl = nd_trim(&decl);
    d->kind = ND_DECL_TYPEDEF;
    if (split_declarator(ctx, &decl, &d->name, &d->target, NULL))
        return ND_ENOMEM;
    if (nd_empty(&d->name)) {
        nd_warn(ctx, loc, "typedef without a name");
        return ND_EPARSE;
    }
    return ND_OK;
}

/* `extern int x;` or `int x[3] = {...};` */
static int parse_variable(
    nd_ctx *ctx, nd_loc loc, const pstring_t *flat, nd_decl *d
) {
    const char *s = pstrbuf(flat);
    size_t n = pstrlen(flat);
    pstring_t decl = nd_slice(s, find_top(s, n, 0, '='));
    decl = nd_trim(&decl);
    d->kind = ND_DECL_VARIABLE;
    if (split_declarator(ctx, &decl, &d->name, &d->return_type, NULL))
        return ND_ENOMEM;
    if (nd_empty(&d->name)) {
        nd_warn(
            ctx,
            loc,
            "cannot parse declaration '%.*s'",
            (int)(n > 60 ? 60 : n),
            s
        );
        return ND_EPARSE;
    }
    return ND_OK;
}

/* Whether `flat` declares a struct, union or enum, with or without a typedef.
   `struct foo bar(...)` returns a struct: a function, not a tag. */
static bool declares_tag(const pstring_t *flat, bool typedefd) {
    size_t skip = typedefd ? 7 : 0;
    pstring_t rest = nd_slice(pstrbuf(flat) + skip, pstrlen(flat) - skip);
    rest = nd_trim(&rest);
    if (!starts_word(&rest, "struct") && !starts_word(&rest, "union")
        && !starts_word(&rest, "enum"))
        return false;

    const char *s = pstrbuf(&rest);
    size_t n = pstrlen(&rest);
    if (find_top(s, n, 0, '{') < n)
        return true;
    return find_top(s, n, 0, '(') >= n;
}

int nd_parse_decl(
    nd_ctx *ctx,
    nd_loc loc,
    const pstring_t *text,
    const nd_settings *settings,
    nd_decl *out
) {
    pstring_t cleaned;
    if (init_decl(ctx, loc, out) || remove_comments(ctx, text, &cleaned))
        return ND_ENOMEM;
    pstring_t t = nd_trim(&cleaned);
    if (nd_empty(&t))
        return ND_EPARSE;
    if (pstrbuf(&t)[0] == '#')
        return parse_macro(ctx, loc, &t, out);

    /* `shown` keeps the layout and attributes, `flat` is what gets parsed */
    pstring_t shown, plain, flat;
    if (nd_parse_strip(ctx, &t, settings, &shown)
        || remove_words(ctx, &shown, is_attribute, settings, &plain)
        || flatten(ctx, &plain, &flat))
        return ND_ENOMEM;

    const char *s = pstrbuf(&flat);
    size_t n = pstrlen(&flat);
    size_t paren = find_top(s, n, 0, '(');
    bool typedefd = starts_word(&flat, "typedef");
    char hidden = '{'; /* what follows this is not displayed */

    int rc;
    if (declares_tag(&flat, typedefd)) {
        rc = parse_tag(ctx, loc, &flat, typedefd, out);
        if (rc == ND_OK && veclen(out->members) > 0)
            rc = attach_member_docs(
                ctx, text, out->kind == ND_DECL_ENUM, out->members
            );
        hidden = 0;
    } else if (typedefd && paren < n) {
        rc = parse_function_like(ctx, loc, &flat, settings, true, out);
    } else if (typedefd) {
        rc = parse_alias(ctx, loc, &flat, out);
    } else if (paren < find_top(s, n, 0, '=')) {
        rc = parse_function_like(ctx, loc, &flat, settings, false, out);
    } else {
        rc = parse_variable(ctx, loc, &flat, out);
        hidden = '=';
    }
    if (rc)
        return rc;

    if (hidden)
        shown = nd_slice(
            pstrbuf(&shown),
            find_top(pstrbuf(&shown), pstrlen(&shown), 0, hidden)
        );
    return display(ctx, &shown, &out->text);
}

/* ------------------------------------------------------------------------ */
/* Blocks                                                                    */
/* ------------------------------------------------------------------------ */

/* Returns the end of the preprocessor directive at `p`. */
static const char *directive_end(const char *p, const char *end) {
    while (p < end && *p != '\n') {
        const char *q = nd_skip_opaque(p, end);
        if (q != p)
            p = q;
        else
            p += *p == '\\' && p + 1 < end ? 2 : 1;
    }
    return p;
}

/* Returns the end of the declaration at `p`: a `;` at depth 0, or the closing
   brace of a function body. */
static const char *declaration_end(const char *p, const char *end) {
    char last = 0; /* last character that isn't blank or in a comment */
    while (p < end && *p != ';') {
        const char *q = nd_skip_opaque(p, end);
        if (q != p) {
            last = *p == '/' ? last : *p;
            p = q;
            continue;
        }
        if (*p == '(' || *p == '[' || *p == '{') {
            bool body = *p == '{' && last == ')';
            p += match_bracket(p, (size_t)(end - p), 0);
            if (p >= end)
                return end;
            if (body)
                return p + 1;
        }
        if (!pf_isspace((unsigned char)*p))
            last = *p;
        p++;
    }
    return p;
}

const char *nd_parse_skip_blank(const char *p, const char *end) {
    while (p < end) {
        if (pf_isspace((unsigned char)*p) || *p == ';')
            p++;
        else if (*p == '/' && nd_skip_opaque(p, end) != p)
            p = nd_skip_opaque(p, end);
        else
            break;
    }
    return p;
}

bool nd_parse_next(const char **cursor, const char *end, pstring_t *out) {
    const char *p = nd_parse_skip_blank(*cursor, end);
    *cursor = p;
    if (p >= end)
        return false;
    *cursor = *p == '#' ? directive_end(p, end) : declaration_end(p, end);
    *out = nd_slice(p, (size_t)(*cursor - p));
    return true;
}

bool nd_parse_is_define(const pstring_t *statement) {
    pstring_t s = nd_trim(statement);
    if (nd_empty(&s) || pstrbuf(&s)[0] != '#')
        return false;
    s = nd_slice(pstrbuf(&s) + 1, pstrlen(&s) - 1);
    s = nd_trim(&s);
    return starts_word(&s, "define");
}

int nd_parse_block(
    nd_ctx *ctx,
    nd_loc loc,
    const pstring_t *block,
    const nd_settings *settings,
    vec(nd_decl) out
) {
    const char *p = pstrbuf(block);
    const char *end = p + pstrlen(block);
    pstring_t statement;
    int count = 0;
    size_t total = 0;

    while (nd_parse_next(&p, end, &statement)) {
        if (pstrbuf(&statement)[0] == '#' && !nd_parse_is_define(&statement))
            continue;
        if (total++ > 0 && !settings->decl_variants)
            continue;
        nd_decl d;
        int rc = nd_parse_decl(ctx, loc, &statement, settings, &d);
        if (rc == ND_ENOMEM)
            return rc;
        if (rc == ND_OK) {
            vecpush(out, &d, 1);
            count++;
        }
    }
    if (total > 1 && !settings->decl_variants)
        nd_warn(
            ctx,
            loc,
            "ignoring %zu extra declaration(s); use "
            "Enable-declaration-variants to document variants",
            total - 1
        );
    return count;
}
