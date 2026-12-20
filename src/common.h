/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

/** Module: Shared types for nanodoc

    Pipeline (each stage only depends on the previous stage's output):

        args.c      argv                  -> nd_options
        extract.c   source text           -> vec(nd_comment)   (comments + keywords + raw declaration blocks)
        parse.c     nd_comment.decl_block -> vec(nd_decl)      (light-weight C declaration parsing)
        transform.c comments + decls      -> nd_document       (what formats consume)
        check.c     text between comments -> warnings          (--undocumented)
        format/NAME.c nd_document           -> files             (json, markdown, html, roff)

    There are no globals: everything is reachable from `nd_ctx`. All objects
    produced by the pipeline are allocated from `nd_ctx.alloc` (an arena) and
    are released together by `nd_ctx_free`, so stages never free individual
    objects. Strings are mostly slices of the loaded source files, which are
    kept alive by the same arena.
*/
#ifndef NANODOC_COMMON_H
#define NANODOC_COMMON_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* pstring asks for SIMD-aligned buffers, which the default arena refuses. */
#define ALLOCATOR_ARENA_ALIGNMENT 64
#include <allocator_arena.h>
#include <cpolyfill/cli.h>
#include <iter/set.h>
#include <iter/vec.h>
#include <pstring/pstring.h>

/* Set by meson.build to the project version. */
#ifndef ND_VERSION
    #define ND_VERSION "unknown"
#endif

/* ------------------------------------------------------------------------ */
/* Status codes, locations and diagnostics                                   */
/* ------------------------------------------------------------------------ */

/** Return values of pipeline functions. `ND_OK` is zero; everything else is
    negative and mirrors the pstring codes where one exists.
*/
enum nd_status {
    ND_OK = 0,
    ND_EIO = -5,
    ND_ENOMEM = -12,
    ND_EINVAL = -22,
    /** Input could not be understood. A warning has been emitted. */
    ND_EPARSE = -100,
};

/** Position inside an input file, used in diagnostics. `line` is 1-based and
    `0` means unknown.
*/
typedef struct nd_loc {
    const char *file;
    size_t line;
} nd_loc;

struct nd_options;

/** Allocator in front of the arena that remembers if anything failed. Appending
    to a string or a vector can be left unchecked: `nd_ctx.memory.failed` is
    tested before any output is written.
*/
typedef struct nd_memory {
    allocator_t alloc; /* has to be the first member */
    allocator_t *inner;
    bool failed;
} nd_memory;

/** Per-run state shared by every stage. */
typedef struct nd_ctx {
    /** Arena for everything that lives until the end of the run. */
    arena_allocator_t arena;
    nd_memory memory;
    allocator_t *alloc;
    pf_cli_t cli;
    const struct nd_options *opts;
    size_t warnings;
    /** Drops warnings, for declarations that are only being looked at. */
    bool muted;
} nd_ctx;

/** Initializes `ctx` (arena, CLI) and registers the PCRE2 pattern engine used
    by the extractor and parser. `opts` must outlive `ctx`.
*/
int nd_ctx_init(nd_ctx *ctx, const struct nd_options *opts);
void nd_ctx_free(nd_ctx *ctx);

/** Prints `file:line: warning: ...` through the CLI and counts it.
    Warnings never abort a stage; the stage skips the offending item.
*/
void nd_warn(nd_ctx *ctx, nd_loc loc, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));
void nd_vwarn(nd_ctx *ctx, nd_loc loc, const char *fmt, va_list args);

/* ------------------------------------------------------------------------ */
/* String helpers                                                            */
/* ------------------------------------------------------------------------ */

/** Slice over `len` bytes at `ptr` (not owned, not necessarily terminated). */
static inline pstring_t nd_slice(const char *ptr, size_t len) {
    pstring_t s = { 0 };
    s.buffer = (char *)(ptr ? ptr : "");
    s.base.length = len;
    s.base.capacity = len;
    return s;
}

/** Slice over a C string. */
static inline pstring_t nd_lit(const char *z) {
    return nd_slice(z, z ? strlen(z) : 0);
}

static inline bool nd_empty(const pstring_t *s) { return pstrlen(s) == 0; }

/** Owned copy of `src` in the arena. */
int nd_dup(nd_ctx *ctx, pstring_t *out, const pstring_t *src);

/** Owned, empty, growable string in the arena (for `pstrcat`, `pstrfmt`). */
int nd_buf(nd_ctx *ctx, pstring_t *out);

/** NUL-terminated copy of `s` in the arena. */
const char *nd_cstr(nd_ctx *ctx, const pstring_t *s);

/** Hash and equality callbacks for a `set(pstring_t)`. */
iter_hash_t nd_hash(const void *item, void *user);
int nd_equal(const void *a, const void *b, void *user);

/** Slice of `s` without leading/trailing ASCII whitespace. */
pstring_t nd_trim(const pstring_t *s);

/** Case-sensitive comparison with a C string. */
static inline bool nd_eq(const pstring_t *s, const char *z) {
    return pstrequals(s, z, 0) != 0;
}

/** Appends `len` bytes (pstrcats treats a zero length as "use strlen"). */
static inline int nd_cat(pstring_t *dst, const char *ptr, size_t len) {
    return len ? (pstrcats(dst, ptr, len) ? ND_ENOMEM : ND_OK) : ND_OK;
}

/** Appends printf-style text (with pstring's `%P`, `%!html` extensions). */
int nd_printf(pstring_t *dst, const char *fmt, ...);

/* ------------------------------------------------------------------------ */
/* Keywords                                                                  */
/* ------------------------------------------------------------------------ */

/** X-macro: X(ID, "Spelling"). Spelling is matched
    case-insensitively. Only spellings listed here are keywords; any other
    `word:` at the start of a line stays part of the Markdown content
    (so "Note:" and "http://" don't need escaping).
*/
#define ND_KEYWORDS(X)                                     \
    X(NAME, "Name")                                        \
    X(MODULE, "Module")                                    \
    X(FILE, "File")                                        \
    X(TITLE, "Title")                                      \
    X(GROUP, "Group")                                      \
    X(PARAMETER, "Parameter")                              \
    X(RETURNS, "Returns")                                  \
    X(ERRORS, "Errors")                                    \
    X(THROWS, "Throws")                                    \
    X(DEPRECATED, "Deprecated")                            \
    X(SINCE, "Since")                                      \
    X(SEE_ALSO, "See-also")                                \
    X(ENABLE_MACRO_GENERICS, "Enable-macro-generics")      \
    X(ENABLE_DECL_VARIANTS, "Enable-declaration-variants") \
    X(CUSTOM_PROTOTYPE, "Custom-prototype")                \
    X(STRIP_DECLARATION, "Strip-declaration")

enum nd_keyword_id {
    ND_KW_NONE = 0,
#define X(id, spelling) ND_KW_##id,
    ND_KEYWORDS(X)
#undef X
        ND_KW_COUNT
};

/** One `Keyword: value` occurrence. `a/b: v` yields one entry per keyword,
    all sharing the same value. `value` is trimmed and already decoded when it
    was quoted (`pstrdec_cstring`), so it may span several lines.
*/
typedef struct nd_keyword {
    enum nd_keyword_id id;
    pstring_t value;
    nd_loc loc;
} nd_keyword;

/** Settings that keywords can change. They are sticky: they persist across
    comments of the same file (and are seeded from `--keywords FILE` for every
    file), except `custom_prototype == ND_PROTO_ONCE`, which is consumed by the
    next documentation comment.
*/
enum nd_proto_mode {
    ND_PROTO_OFF,
    ND_PROTO_ON,
    ND_PROTO_ONCE,
};

typedef struct nd_settings {
    bool macro_generics;
    bool decl_variants;
    enum nd_proto_mode custom_prototype;
    /** Macro names removed from declarations (e.g. `API`, `NORETURN`). */
    vec(pstring_t) strip;
} nd_settings;

/* ------------------------------------------------------------------------ */
/* Extracted comments (extract.c output)                                      */
/* ------------------------------------------------------------------------ */

/** A documentation comment together with its still-unparsed declarations. */
typedef struct nd_comment {
    nd_loc loc;
    vec(nd_keyword) keywords;
    /** Markdown body: comment markers removed, keyword lines removed,
        dedented. Empty for keyword-only comments.
    */
    pstring_t content;
    /** Text up to the first double newline (outside braces/parens) after the
        comment. Contains one or more declarations, or is empty.
    */
    pstring_t decl_block;
    /** Custom prototype taken from the start of `content`, if enabled. */
    pstring_t prototype;
    /** Settings in effect for this comment (snapshot, `strip` is shared). */
    nd_settings settings;
} nd_comment;

/* ------------------------------------------------------------------------ */
/* Parsed declarations (parse.c output)                                       */
/* ------------------------------------------------------------------------ */

enum nd_decl_kind {
    ND_DECL_UNKNOWN,
    ND_DECL_FUNCTION,   /* int foo(int a);              */
    ND_DECL_MACRO,      /* #define FOO 1                */
    ND_DECL_MACRO_FUNC, /* #define FOO(a, b) ...        */
    ND_DECL_STRUCT,
    ND_DECL_UNION,
    ND_DECL_ENUM,
    ND_DECL_TYPEDEF,  /* typedef int (*fn)(void);     */
    ND_DECL_VARIABLE, /* extern int counter;          */
};

/** Parameter of a function, macro function or function-pointer typedef. */
typedef struct nd_param {
    pstring_t type; /* `const char *`, empty for macros */
    pstring_t name; /* `argv`, empty if unnamed */
    pstring_t decl; /* full text, `char *argv[]` */
    bool variadic;
} nd_param;

/** Member of a struct/union or enumerator. */
typedef struct nd_member {
    pstring_t decl; /* `int x;` or `FOO = 3` */
    pstring_t type; /* empty for enumerators */
    pstring_t name;
    pstring_t value;  /* enumerator value */
    pstring_t doc;    /* text of its doc comments, before or after it */
    size_t statement; /* members of `int a, b;` share one */
} nd_member;

typedef struct nd_decl {
    enum nd_decl_kind kind;
    nd_loc loc;
    pstring_t name;
    /** Declaration as it should be shown: whitespace normalized, function
        bodies and `Strip-declaration` macros removed.
    */
    pstring_t text;
    pstring_t return_type;
    vec(nd_param) params;
    vec(nd_member) members;
    /** For typedefs: the aliased type or tag; for generic macros: `T`. */
    pstring_t target;
} nd_decl;

/* ------------------------------------------------------------------------ */
/* Document model (transform.c output, format input)                          */
/* ------------------------------------------------------------------------ */

/** Documentation of a parameter: merges the parsed parameter with the
    optional `Parameter:` keyword. Parameters without text are still listed.
*/
typedef struct nd_param_doc {
    pstring_t name;
    pstring_t type;
    pstring_t description; /* empty if undocumented */
} nd_param_doc;

typedef struct nd_entry {
    enum nd_decl_kind kind;
    nd_loc loc;
    /** Display name: `Name:` keyword or the main declaration's name. */
    pstring_t name;
    /** Unique, URL/filename-safe identifier (anchor, ROFF tag, file name). */
    pstring_t id;
    /** Index into `nd_module.groups`, or `-1` when ungrouped. */
    long group;
    /** First paragraph of the content. */
    pstring_t summary;
    /** Markdown content including the summary. */
    pstring_t content;
    /** Text shown as prototype: custom one, or the declarations joined. */
    pstring_t prototype;
    /** Declarations; item 0 is the main one, the rest are variants. */
    vec(nd_decl) decls;
    vec(nd_param_doc) params;
    /** Members of the main declaration, described by their doc comments. */
    vec(nd_param_doc) members;
    pstring_t returns;
    pstring_t errors;
    pstring_t throws;
    /** Empty if not deprecated; never empty otherwise. */
    pstring_t deprecated;
    pstring_t since;
    /** Markdown; names are code spans, so that formats can link them. */
    pstring_t see_also;
} nd_entry;

typedef struct nd_group {
    pstring_t name;
    vec(size_t) entries; /* indices into nd_module.entries, in source order */
} nd_group;

/** One input file. */
typedef struct nd_module {
    pstring_t path;
    /** `Module/File/Title:` value, or the file's base name. */
    pstring_t name;
    pstring_t id;
    /** Content of the comment that carried the `Module/File/Title` keyword. */
    pstring_t content;
    vec(nd_entry) entries;
    vec(nd_group) groups;
} nd_module;

/** Name that a code span can refer to. Every name is listed under its module
    and once, for its first definition, under no module (`NULL`).
*/
typedef struct nd_symbol {
    const nd_module *scope;
    pstring_t name;
    nd_module *module;
    nd_entry *entry;
} nd_symbol;

typedef struct nd_document {
    vec(nd_module) modules;
    set(pstring_t) ids; /* of the modules */
    set(nd_symbol) symbols;
} nd_document;

#endif /* NANODOC_COMMON_H */
