--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fnmatch()'s bracket sets: negation, POSIX classes, escapes and FNM_CASEFOLD
--DESCRIPTION--
The bracket-set rules of the C library's fnmatch() that php calls off Windows:
`[!...]` and `[^...]` negate, the POSIX classes work inside a set, FNM_CASEFOLD
reaches members and ranges, and a `]` first in a set stands for itself. php's
Windows build has its own BSD matcher with other answers to most of these
(fnmatch_windows_bsd_matcher.phpt), so both engines skip there.
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') echo "skip php's Windows build has its own BSD fnmatch"; ?>
--FILE--
<?php
/* `^` is a second negation spelling here (glob() reads it as a member). */
foreach ([['*[ab]', 'xa'], ['*[ab]', 'xc'], ['a*[0-9]', 'a12'], ['*[[:digit:]]', 'ab1'],
          ['*[!a]', 'xb'], ['*[!a]', 'xa'], ['[!a]', 'b'], ['[!a]', 'a'],
          ['[^a]', 'b'], ['[^a]', 'a'], ['[^a]', '^'], ['[!]a]', ']'], ['[!]]', 'a'],
          ['[[:alpha:]]', 'a'], ['[[:upper:]]', 'A'], ['[[:upper:]]', 'a'],
          ['[[:punct:]]', '.'], ['[[:space:]]', ' '], ['[[:xdigit:]]', 'f'],
          ['[[:nope:]]', 'n'], ['[a-c]', 'b'], ['[!a-c]', 'd'],
          ['[]]', ']'], ['a\\*', 'a*'], ['a\\*', 'ab']] as [$glbP, $glbS]) {
    echo str_pad(json_encode($glbP), 16), ' vs ', str_pad(json_encode($glbS), 6),
         ' plain=', var_export(fnmatch($glbP, $glbS), true),
         /* a character CLASS under FNM_CASEFOLD is the C library's answer --
          * glibc never folds one, BSD's fnmatch folds the string first -- so
          * that cell is not pinned */
         ' fold=', str_contains($glbP, '[:') ? '-' : var_export(fnmatch($glbP, $glbS, FNM_CASEFOLD), true),
         ' noesc=', var_export(fnmatch($glbP, $glbS, FNM_NOESCAPE), true), "\n";
}
/* FNM_CASEFOLD reaches members and ranges. */
foreach ([['[a-c]', 'B'], ['[A-C]', 'b'], ['[!a-c]', 'A'], ['[abc]', 'B']] as [$glbP, $glbS]) {
    echo str_pad(json_encode($glbP), 16), ' vs ', str_pad(json_encode($glbS), 6),
         ' plain=', var_export(fnmatch($glbP, $glbS), true),
         ' fold=', var_export(fnmatch($glbP, $glbS, FNM_CASEFOLD), true), "\n";
}

--EXPECT--
"*[ab]"          vs "xa"   plain=true fold=true noesc=true
"*[ab]"          vs "xc"   plain=false fold=false noesc=false
"a*[0-9]"        vs "a12"  plain=true fold=true noesc=true
"*[[:digit:]]"   vs "ab1"  plain=true fold=- noesc=true
"*[!a]"          vs "xb"   plain=true fold=true noesc=true
"*[!a]"          vs "xa"   plain=false fold=false noesc=false
"[!a]"           vs "b"    plain=true fold=true noesc=true
"[!a]"           vs "a"    plain=false fold=false noesc=false
"[^a]"           vs "b"    plain=true fold=true noesc=true
"[^a]"           vs "a"    plain=false fold=false noesc=false
"[^a]"           vs "^"    plain=true fold=true noesc=true
"[!]a]"          vs "]"    plain=false fold=false noesc=false
"[!]]"           vs "a"    plain=true fold=true noesc=true
"[[:alpha:]]"    vs "a"    plain=true fold=- noesc=true
"[[:upper:]]"    vs "A"    plain=true fold=- noesc=true
"[[:upper:]]"    vs "a"    plain=false fold=- noesc=false
"[[:punct:]]"    vs "."    plain=true fold=- noesc=true
"[[:space:]]"    vs " "    plain=true fold=- noesc=true
"[[:xdigit:]]"   vs "f"    plain=true fold=- noesc=true
"[[:nope:]]"     vs "n"    plain=false fold=- noesc=false
"[a-c]"          vs "b"    plain=true fold=true noesc=true
"[!a-c]"         vs "d"    plain=true fold=true noesc=true
"[]]"            vs "]"    plain=true fold=true noesc=true
"a\\*"           vs "a*"   plain=true fold=true noesc=false
"a\\*"           vs "ab"   plain=false fold=false noesc=false
"[a-c]"          vs "B"    plain=false fold=true
"[A-C]"          vs "b"    plain=false fold=true
"[!a-c]"         vs "A"    plain=true fold=false
"[abc]"          vs "B"    plain=false fold=true
