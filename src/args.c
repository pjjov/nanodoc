/* nanodoc -- minimalistic documentation generator

    Copyright (C) 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: GPL-3.0-or-later

    Look at the COPYING file for more information.
*/

#include "args.h"

#define PF_ARGPARSE_HELP_SHORT 'h'
#include <pf_argparse.h>

static const pf_option_enum_t format_names[] = {
    { "json", ND_FORMAT_JSON },
    { "md", ND_FORMAT_MARKDOWN },
    { "markdown", ND_FORMAT_MARKDOWN },
    { "html", ND_FORMAT_HTML },
    { "man", ND_FORMAT_ROFF },
    { "roff", ND_FORMAT_ROFF },
    { NULL, 0 },
};

struct args_state {
    nd_ctx *ctx;
    nd_options *opts;
};

static int on_item(struct pf_argparser *p, void *user) {
    struct args_state *st = user;
    nd_options *o = st->opts;
    int format = (int)o->format;
    char *str = NULL;

    int commonFlags = PF_COMMON_HELP | PF_COMMON_VERSION | PF_COMMON_VERBOSE
        | PF_COMMON_QUIET | PF_COMMON_COLOR;

    if (pf_option_common(p, commonFlags))
        return PF_ARGPARSE_OK;

    if (pf_is_param(p, -1))
        return PF_ARGPARSE_OK; /* collected in p->paramv */

    if (pf_option_enum(p, "format", 'f', format_names, &format)) {
        o->format = (enum nd_format_id)format;
    } else if (pf_option_string(p, "output", 'o', &str)) {
        o->output = str;
    } else if (pf_option_bool(p, "split", 's', (pf_bool *)&o->split)) {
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
    } else if (pf_option_toggle(p, "toc", 0, (pf_bool *)&o->toc)) {
    } else if (pf_option_bool(p, "synopsis", 0, (pf_bool *)&o->synopsis)) {
    } else if (pf_option_bool(p, "strict", 0, (pf_bool *)&o->strict)) {
    } else if (pf_option_string(p, "man-section", 0, &str)) {
        o->man_section = str;
    } else if (pf_option_string(p, "man-source", 0, &str)) {
        o->man_source = str;
    } else if (pf_option_string(p, "man-manual", 0, &str)) {
        o->man_manual = str;
    } else if (pf_option_string(p, "man-date", 0, &str)) {
        o->man_date = str;
    }
    return PF_ARGPARSE_OK;
}

static void print_usage(nd_ctx *ctx, struct pf_argparser *p) {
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
    pf_argparser_help_options(
        p,
        PF_COMMON_HELP | PF_COMMON_VERSION | PF_COMMON_VERBOSE | PF_COMMON_QUIET
            | PF_COMMON_COLOR
    );
}

int nd_args_parse(nd_ctx *ctx, int argc, char *argv[], nd_options *out) {
    memset(out, 0, sizeof(*out));
    out->format = ND_FORMAT_MARKDOWN;
    out->toc = true;
    out->man_section = "3";
    out->inputs = vecnew(const char *, ctx->alloc);

    struct pf_argparser p;
    if (pf_argparser_init(&p, argc, argv))
        return ND_ENOMEM;
    pf_argparser_set_cli(&p, &ctx->cli);
    p.errPrefix = "nanodoc: ";

    struct args_state st = { ctx, out };
    int rc = pf_argparser_run(&p, on_item, &st);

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
