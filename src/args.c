/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "args.h"

#include <cpolyfill/argparse.h>

static const pf_option_enum_t format_names[] = {
    { "json", ND_FORMAT_JSON },
    { "md", ND_FORMAT_MARKDOWN },
    { "markdown", ND_FORMAT_MARKDOWN },
    { "html", ND_FORMAT_HTML },
    { "man", ND_FORMAT_ROFF },
    { "roff", ND_FORMAT_ROFF },
    { NULL, 0 },
};

#define COMMON_OPTIONS                                                        \
    (PF_COMMON_HELP | PF_COMMON_VERSION | PF_COMMON_VERBOSE | PF_COMMON_QUIET \
     | PF_COMMON_COLOR)

static int on_item(pf_argparser_t *p, void *user) {
    nd_options *o = user;
    int format = (int)o->format;
    char *str = NULL;

    if (pf_option_common(p, COMMON_OPTIONS))
        return 0;

    if (pf_param_is(p, -1))
        return 0; /* collected in p->paramv */

    if (pf_option_enum(p, "format", 'f', format_names, &format)) {
        o->format = (enum nd_format_id)format;
    } else if (pf_option_string(p, "output", 'o', &str)) {
        o->output = str;
    } else if (pf_option_bool(p, "split", 's', &o->split)) {
    } else if (pf_option_string(p, "keywords", 'k', &str)) {
        o->keywords_file = str;
    } else if (pf_option_string(p, "title", 't', &str)) {
        o->title = str;
    } else if (pf_option_string(p, "header", 0, &str)) {
        o->header_file = str;
    } else if (pf_option_string(p, "footer", 0, &str)) {
        o->footer_file = str;
    } else if (pf_option_string(p, "css", 0, &str)) {
        o->css_file = str;
    } else if (pf_option_toggle(p, "toc", 0, &o->toc)) {
    } else if (pf_option_bool(p, "synopsis", 0, &o->synopsis)) {
    } else if (pf_option_bool(p, "strict", 0, &o->strict)) {
    } else if (pf_option_bool(p, "undocumented", 0, &o->undocumented)) {
    } else if (pf_option_string(p, "include-dir", 0, &str)) {
        o->include_dir = str;
    } else if (pf_option_string(p, "man-name", 0, &str)) {
        o->man_name = str;
    } else if (pf_option_string(p, "man-section", 0, &str)) {
        o->man_section = str;
    } else if (pf_option_string(p, "man-source", 0, &str)) {
        o->man_source = str;
    } else if (pf_option_string(p, "man-manual", 0, &str)) {
        o->man_manual = str;
    } else if (pf_option_string(p, "man-date", 0, &str)) {
        o->man_date = str;
    }
    return 0;
}

static void print_usage(nd_ctx *ctx, pf_argparser_t *p) {
    pf_cli_t *c = &ctx->cli;
    pf_cli_printf(c, "Usage: nanodoc [options] header.h...\n\n");
    pf_cli_printf(
        c, "Generates documentation from doc comments in C headers.\n"
    );

    pf_cli_help_section(c, "Output");
    pf_cli_help_definition(
        c, "-f, --format=FMT", "json, md, html or man (default: md)."
    );
    pf_cli_help_definition(
        c,
        "-o, --output=PATH",
        "Output file, or directory with --split (default: stdout)."
    );
    pf_cli_help_definition(
        c, "-s, --split", "One file per module (md, html) or per entry (man)."
    );
    pf_cli_help_definition(c, "-t, --title=TEXT", "Document title.");
    pf_cli_help_definition(
        c, "    --header=FILE", "Text inserted before the content."
    );
    pf_cli_help_definition(
        c, "    --footer=FILE", "Text inserted after the content."
    );

    pf_cli_help_section(c, "Input");
    pf_cli_help_definition(
        c, "-k, --keywords=FILE", "Keyword lines applied before every input."
    );
    pf_cli_help_definition(
        c, "    --strict", "Exit with an error if any warning was emitted."
    );
    pf_cli_help_definition(
        c,
        "    --undocumented",
        "Warn about public declarations without documentation."
    );

    pf_cli_help_section(c, "HTML");
    pf_cli_help_definition(
        c, "    --css=FILE", "Extra CSS embedded in the page."
    );
    pf_cli_help_definition(
        c, "    --[no-]toc", "Table of contents (default: on)."
    );

    pf_cli_help_section(c, "Manual pages");
    pf_cli_help_definition(c, "    --synopsis", "Generate a SYNOPSIS section.");
    pf_cli_help_definition(
        c,
        "    --include-dir=DIR",
        "Show #include paths relative to DIR (default: file name only)."
    );
    pf_cli_help_definition(
        c,
        "    --man-name=NAME",
        "Page name (default: the title); not used with --split."
    );
    pf_cli_help_definition(
        c, "    --man-section=N", "Manual section (default: 3)."
    );
    pf_cli_help_definition(
        c, "    --man-source=TEXT", "Source, e.g. 'libfoo 1.2'."
    );
    pf_cli_help_definition(
        c, "    --man-manual=TEXT", "Manual name, e.g. 'libfoo manual'."
    );
    pf_cli_help_definition(
        c, "    --man-date=TEXT", "Date shown in the footer."
    );

    pf_cli_help_section(c, "General");
    pf_cli_help_options(c, p, COMMON_OPTIONS);
}

int nd_args_parse(nd_ctx *ctx, int argc, char *argv[], nd_options *out) {
    memset(out, 0, sizeof(*out));
    out->format = ND_FORMAT_MARKDOWN;
    out->toc = true;
    out->man_section = "3";
    out->inputs = vecnew(const char *, ctx->alloc);

    pf_argparser_t p;
    if (pf_argparser_init(&p, argc, argv))
        return ND_ENOMEM;

    p.err_prefix = "nanodoc: ";
    pf_argparser_set_short(&p, PF_COMMON_HELP, 'h');

    pf_cli_bind_args(&ctx->cli, &p);
    int rc = pf_argparser_run(&p, on_item, out);
    pf_cli_apply_args(&ctx->cli, &p);

    for (int i = 0; i < p.paramc; i++) {
        const char *path = p.paramv[i];
        vecpush(out->inputs, &path, 1);
    }

    int result = ND_OK;
    if (p.help) {
        print_usage(ctx, &p);
        result = 1;
    } else if (p.version) {
        pf_argparser_print_version(&p, "nanodoc", ND_VERSION);
        result = 1;
    } else if (rc) {
        result = ND_EINVAL;
    } else if (ctx->memory.failed) {
        pf_argparser_error(&p, "out of memory");
        result = ND_ENOMEM;
    } else if (veclen(out->inputs) == 0) {
        pf_argparser_error(&p, "no input files (see --help)");
        result = ND_EINVAL;
    } else if (
        out->split && (!out->output || strcmp(out->output, "-") == 0)
        && out->format != ND_FORMAT_JSON
    ) {
        pf_argparser_error(&p, "--split needs --output=DIRECTORY");
        result = ND_EINVAL;
    }

    pf_argparser_free(&p);
    return result;
}
