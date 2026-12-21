#!/bin/sh
# Usage: regress.sh NANODOC
# Behaviour that the golden tests can't show: line endings, split output,
# warnings and exit codes.
exe=$(realpath "$1")
root=$(cd "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
cd "$tmp" || exit 1
failed=0

fail() {
    echo "FAIL: $1"
    failed=1
}
# has NAME TEXT: the file `out` contains a line with TEXT
has() { grep -qF -- "$2" out || { fail "$1: missing '$2'"; cat out; }; }
hasnt() { ! grep -qF -- "$2" out || { fail "$1: unexpected '$2'"; cat out; }; }
# code NAME EXPECTED COMMAND...
code() {
    name=$1 expected=$2
    shift 2
    "$@" > out 2>&1
    actual=$?
    [ $actual -eq "$expected" ] || fail "$name: exit code $actual"
}

# Names that only differ in case used to share an id and a file.
cat > ids.h <<'EOF'
/** Upper. */
int Foo(void);

/** Lower. */
int foo(void);
EOF
code ids 0 "$exe" -f man -s -o man ids.h
[ -f man/foo.3 ] && [ -f man/foo-2.3 ] || fail "ids: a page is missing"

# A module called index must not replace the index page.
printf '/** Module: One */\n' > index.h
code index 0 "$exe" -f html -s -o html index.h ids.h
[ -f html/index-2.html ] || fail "index: the module has no page"
cp html/index.html out
has index 'href="ids.html"'

# The first character after a line continuation used to be skipped.
cat > continued.h <<'EOF'
/** Macro. */
#define ONE(x) do { \
} while (0)

/** Function. */
int after(void);
EOF
code continuation 0 "$exe" --strict continued.h
has continuation '## `after`'

# CRLF files give the same output as LF files.
"$exe" -k "$root/test/keywords.txt" "$root/test/sample.h" > lf
sed 's/$/\r/' "$root/test/sample.h" > sample.h
code crlf 0 "$exe" --strict -k "$root/test/keywords.txt" sample.h
cmp -s lf out || fail "crlf: the output differs"

# Directives can have blanks after the '#'.
printf '/** Spaced. */\n#  define SPACED 1\n' > spaced.h
code directive 0 "$exe" --strict spaced.h
has directive '## `SPACED`'

# Raw HTML headings must not change how a heading is closed.
printf '/** T.\n\n    # a <h5>x</h5> b\n*/\nint f(void);\n' > heading.h
code heading 0 "$exe" -f html heading.h
has heading '<h3>a <h5>x</h5> b</h3>'

# Macro arguments of .TH are escaped.
code quotes 0 "$exe" -f man --man-source 'a"b' ids.h
has quotes '"a\(dqb"'

# Include paths in SYNOPSIS are relative to --include-dir.
mkdir -p inc/lib incl
printf '/** Module: Some bars. */\n\n/** Bar. */\nint bar(void);\n' > inc/lib/bar.h
cp inc/lib/bar.h incl/bar.h
code include-default 0 "$exe" -f man --synopsis inc/lib/bar.h
has include-default '#include <bar.h>'
has include-default '.TH "SOME BARS."'
for dir in inc ./inc/ inc/lib/..; do
    code "include $dir" 0 "$exe" --strict -f man --synopsis \
        --include-dir="$dir" ./inc//lib/bar.h
    has "include $dir" '#include <lib/bar.h>'
done
code include-cwd 0 "$exe" --strict -f man --synopsis --include-dir=. inc/lib/bar.h
has include-cwd '#include <inc/lib/bar.h>'
code include-abs 0 "$exe" --strict -f man --synopsis \
    --include-dir="$tmp/inc" "$tmp/inc/lib/bar.h"
has include-abs '#include <lib/bar.h>'
code include-split 0 "$exe" --strict -f man -s -o split --synopsis \
    --include-dir=inc inc/lib/bar.h
cp split/bar.3 out
has include-split '#include <lib/bar.h>'
code include-outside 1 "$exe" --strict -f man --synopsis --include-dir=inc incl/bar.h
has include-outside "incl/bar.h: warning: not inside of 'inc'"
has include-outside '#include <bar.h>'

# --man-name names the page and keeps the title as the description.
code man-name 0 "$exe" -f man --man-name=lib-bar inc/lib/bar.h
has man-name '.TH "LIB\-BAR" "3"'
has man-name 'lib\-bar \- Some bars.'

# Man pages show the URL after the link text, which used to be freed memory
# for URLs with entities.
printf '/** See [a](http://x/?a&amp;b). */\nint f(void);\n' > url.h
code url 0 "$exe" -f man url.h
has url 'a (http://x/?a&b)'
code url-html 0 "$exe" -f html url.h
has url-html 'href="http://x/?a&amp;b"'


# Undocumented declarations.
cat > coverage.h <<'EOF'
#ifndef COVERAGE_H
#define COVERAGE_H
#include <stddef.h>
extern "C" {
/** Documented. */
int documented(void);

int missing(int a);
#define VALUE 3
struct forward;
int _private(void);
static inline int body(void) { return 1; }
}
#endif
EOF
code coverage 1 "$exe" --undocumented --strict coverage.h
has coverage "coverage.h:8: warning: 'missing' is not documented"
has coverage "coverage.h:9: warning: 'VALUE' is not documented"
has coverage "coverage.h:12: warning: 'body' is not documented"
[ "$(grep -c 'not documented' out)" -eq 3 ] || fail "coverage: extra warnings"

# --quiet hides warnings, but not from --strict.
code quiet 1 "$exe" -q --strict --undocumented -o /dev/null coverage.h
[ ! -s out ] || fail "quiet: something was printed"

code missing-file 1 "$exe" nothing.h
code usage 2 "$exe" --no-such-option
if [ -c /dev/full ]; then
    "$exe" ids.h > /dev/full 2> out && fail "full: the error was ignored"
    has full 'cannot write output'
fi

# Links between the pages of a split document.
printf '/** Other, see `Foo()`. */\nint other(void);\n' > other.h
code links 0 "$exe" -s -o md other.h ids.h
cp md/other.md out
has links '[`Foo()`](ids.md#foo)'

exit $failed
