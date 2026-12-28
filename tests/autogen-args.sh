#!/bin/sh
#
# autogen-args.sh - Test autogen.sh arguments to configure and program search
#
# USAGE:
#   autogen-args.sh
#
# Runs autogen.sh in a scratch directory with stub autotools and a stub
# configure that records the arguments it was given, one per line in
# angle brackets.  Then checks which programs it finds in PATH.
#
# Regression test for https://github.com/dajobe/raptor/issues/180
# and https://github.com/dajobe/raptor/issues/191
#
# Configuration is affected by environment variables as follows:
#
# srcdir (default: directory of this script)
#  The tests source directory, set by automake.
#
# AUTOGEN_SHELL (default /bin/sh)
#  Shell to run autogen.sh with
#   e.g. AUTOGEN_SHELL=/bin/dash ./autogen-args.sh
#
# This script is in the public domain
#

srcdir=${srcdir-$(dirname "$0")}
AUTOGEN_SHELL=${AUTOGEN_SHELL-/bin/sh}

# The caller's settings must not affect the test
unset DRYRUN NOCONFIGURE SRCDIR STUB_STATUS

program=$(basename "$0")

autogen=$(cd "$srcdir/.." && pwd)/autogen.sh
if test ! -f "$autogen"; then
  echo "$program: ERROR: $autogen not found"
  exit 1
fi

work=$(mktemp -d "$(pwd)/autogen-args-XXXXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM

mkdir "$work/tools" || exit 1
cd "$work" || exit 1

# These make autogen.sh add all of its optional default arguments
printf '%s\n' \
  'AC_INIT([stub], [1.0])' \
  'AM_SILENT_RULES([yes])' \
  'GTK_DOC_CHECK([1.3])' > configure.ac

for tool in automake aclocal autoconf autoheader libtoolize gtkdocize; do
  printf '%s\n' '#!/bin/sh' "echo '$tool (stub) 99.0.0'" > "tools/$tool"
done

# shellcheck disable=SC2016
printf '%s\n' '#!/bin/sh' \
  'printf "<%s>\n" "$@" > args.txt' \
  'exit "${STUB_STATUS-0}"' > configure

chmod +x tools/* configure

# Relative paths, since the build directory name may contain spaces
AUTOMAKE=./tools/automake
ACLOCAL=./tools/aclocal
AUTOCONF=./tools/autoconf
AUTOHEADER=./tools/autoheader
LIBTOOLIZE=./tools/libtoolize
GTKDOCIZE=./tools/gtkdocize
CONFIG_DIR=./no-config-dir
export AUTOMAKE ACLOCAL AUTOCONF AUTOHEADER LIBTOOLIZE GTKDOCIZE CONFIG_DIR

# autogen.sh looks at every directory in PATH, which is slow and not
# needed here, so use a short PATH if it has everything
short_path=/usr/bin:/bin
if (PATH=$short_path
    for tool in awk basename cat cmp diff find grep mktemp sed tr wc; do
      command -v "$tool" >/dev/null || exit 1
    done); then
  PATH=$short_path
  export PATH
fi

failures=0

fail() {
  echo "$program: FAILED: $1"
  failures=$((failures + 1))
}

# Run autogen.sh with the given arguments, setting $rc
run_autogen() {
  rm -f args.txt
  "$AUTOGEN_SHELL" "$autogen" "$@" > output.txt 2>&1
  rc=$?
}

# Check that configure got the default arguments followed by the given ones
check_args() {
  ca_name=$1
  shift
  printf '<%s>\n' --enable-maintainer-mode --enable-gtk-doc \
    --enable-silent-rules "$@" > expected.txt
  if test ! -f args.txt; then
    fail "$ca_name: configure was not run"
    cat output.txt
  elif ! cmp -s expected.txt args.txt; then
    fail "$ca_name: configure got the wrong arguments"
    diff expected.txt args.txt
  fi
}

# USAGE: check NAME [ARG...]
# Check a normal run, then that running the command which a dry run
# prints gives configure the same arguments.
check() {
  name=$1
  shift
  echo "$program: Checking $name"

  run_autogen "$@"
  if test "$rc" -ne 0; then
    fail "$name: autogen.sh exited with status $rc"
  fi
  check_args "$name" "$@"

  DRYRUN=1
  export DRYRUN
  run_autogen "$@"
  unset DRYRUN
  if test "$rc" -ne 0; then
    fail "$name: autogen.sh dry run exited with status $rc"
  fi
  if test -f args.txt; then
    fail "$name: configure was run by a dry run"
  fi
  sed -n '/^\.\/configure /,$p' output.txt > command.sh
  /bin/sh ./command.sh
  check_args "$name (dry run)" "$@"
}

newline='
'

check 'no arguments'
check 'ordinary arguments' --disable-gtk-doc --prefix=/usr/local CC=gcc
check 'space-separated lists' \
  --enable-serializers='rdfxml rdfxml-abbrev turtle' \
  --enable-parsers='rdfxml ntriples turtle' --with-www=none
check 'multiple flags' CFLAGS='-g -O2' CPPFLAGS='-DA="x  y"'
# shellcheck disable=SC2016
check 'shell syntax' '$HOME' '`echo x`' '$(echo x)' '*' 'a;b' "it's" 'a\nb' \
  '#c' '~'
check 'empty argument' '' --with-www=
check 'newlines' "a${newline}b" "c${newline}"

echo "$program: Checking no arguments warning"
run_autogen
grep 'WARNING: Running .configure. with no arguments' output.txt >/dev/null \
  || fail 'no warning without arguments'
run_autogen --with-www=none
grep 'WARNING: Running .configure. with no arguments' output.txt >/dev/null \
  && fail 'warning given with arguments'

echo "$program: Checking NOCONFIGURE"
NOCONFIGURE=1
export NOCONFIGURE
run_autogen --enable-parsers='rdfxml turtle'
if test "$rc" -ne 0; then
  fail "NOCONFIGURE: autogen.sh exited with status $rc"
fi
if test -f args.txt; then
  fail 'NOCONFIGURE: configure was run'
fi
if grep '/configure' output.txt >/dev/null; then
  fail 'NOCONFIGURE: configure command was printed'
fi
unset NOCONFIGURE

echo "$program: Checking configure failure"
STUB_STATUS=3
export STUB_STATUS
run_autogen --with-www=none
if test "$rc" -ne 1; then
  fail "configure failure: autogen.sh exited with status $rc, expected 1"
fi
unset STUB_STATUS

# The rest searches PATH for the programs.  It has relative directories,
# since the build directory name may contain spaces, and no system ones,
# since those may have real autotools.
unset AUTOMAKE ACLOCAL AUTOCONF AUTOHEADER LIBTOOLIZE GTKDOCIZE

mkdir basic newer older ancient
for tool in awk basename cat expr find grep mktemp rm sed tr wc; do
  ln -s "$(command -v "$tool")" "basic/$tool"
done

# USAGE: make_programs DIR VERSION
make_programs() {
  # macOS has libtoolize as glibtoolize
  for tool in automake aclocal autoconf autoheader libtoolize glibtoolize \
    gtkdocize; do
    printf '%s\n' '#!/bin/sh' "echo '$tool (stub) $2'" > "$1/$tool"
    chmod +x "$1/$tool"
  done
}
make_programs newer 99.0.0
make_programs older 98.0.0
make_programs ancient 0.1.0

# USAGE: run_search PATH
# Run autogen.sh with the given PATH but not configure, setting $rc
run_search() {
  (PATH=$1
   NOCONFIGURE=1
   export PATH NOCONFIGURE
   "$AUTOGEN_SHELL" "$autogen") > output.txt 2>&1
  rc=$?
}

# USAGE: check_output NAME TEXT
check_output() {
  if ! grep -F -e "$2" output.txt >/dev/null; then
    fail "$1: output does not contain: $2"
    cat output.txt
  fi
}

for dirs in ./newer:./older ./older:./newer; do
  name="newest programs in $dirs"
  echo "$program: Checking $name"
  run_search "./basic:$dirs"
  if test "$rc" -ne 0; then
    fail "$name: autogen.sh exited with status $rc"
  fi
  check_output "$name" 'Running ./newer/automake '
  check_output "$name" 'Running ./newer/autoconf '
done

echo "$program: Checking missing programs"
run_search ./basic
if test "$rc" -ne 1; then
  fail "missing programs: autogen.sh exited with status $rc, expected 1"
fi
check_output 'missing programs' "You must have 'automake' installed"

echo "$program: Checking programs that are too old"
run_search ./basic:./ancient
if test "$rc" -ne 1; then
  fail "old programs: autogen.sh exited with status $rc, expected 1"
fi
check_output 'old programs' "'automake' version 000100 in ./ancient is too old"

if test "$failures" -ne 0; then
  echo "$program: $failures checks FAILED"
  exit 1
fi
echo "$program: All checks passed"
exit 0
