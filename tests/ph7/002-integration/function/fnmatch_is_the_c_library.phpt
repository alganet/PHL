--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fnmatch() answers what the C library's fnmatch() answers
--SKIPIF--
<?php if (PHP_OS_FAMILY !== 'Linux') die('skip glibc fnmatch() answers'); ?>
--FILE--
<?php
// fnmatch() is the C library's: in the process's UTF-8 LC_CTYPE a `?` takes a
// whole character, a trailing escape matches nothing, an unterminated `[` is a
// literal, and glibc's own flag bits (FNM_LEADING_DIR, FNM_EXTMATCH) are honoured
// because php passes the flags through. A path argument that cannot be a path is
// refused before the library is asked.
$cases = [
    ['?', "é", 0], ['??', "é", 0], ['a\\', 'a\\', 0], ['a\\', 'a', 0],
    ['[ab', '[ab', 0], ['[ab', 'a', 0], ['[[:alpha:]]', "é", 0],
    ['*.txt', 'dir/a.txt', FNM_PATHNAME], ['*', '.hidden', FNM_PERIOD],
    ['A*', 'abc', FNM_CASEFOLD], ['[A-C]', 'b', FNM_CASEFOLD], ['\\*', '\\*', FNM_NOESCAPE],
    ['a', 'a/b/c', 8 /* FNM_LEADING_DIR */], ['+(ab)', 'abab', 32 /* FNM_EXTMATCH */],
    ['[!a]', 'b', 0], ['[^a]', 'b', 0], ['[]]', ']', 0], ['[a-]', '-', 0],
];
foreach ($cases as [$p, $s, $f]) {
    echo json_encode($p), ' ', bin2hex($s), ' ', $f, ' ', var_export(fnmatch($p, $s, $f), true), "\n";
}
var_dump(fnmatch(str_repeat('a', 5000), 'a'));
var_dump(fnmatch('a', str_repeat('a', 4096)));
var_dump(fnmatch('*', str_repeat('a', 4095)));
--EXPECTF--
"?" c3a9 0 true
"??" c3a9 0 true
"a\\" 615c 0 false
"a\\" 61 0 false
"[ab" 5b6162 0 true
"[ab" 61 0 false
"[[:alpha:]]" c3a9 0 true
"*.txt" 6469722f612e747874 1 false
"*" 2e68696464656e 4 false
"A*" 616263 16 true
"[A-C]" 62 16 true
"\\*" 5c2a 2 true
"a" 612f622f63 8 true
"+(ab)" 61626162 32 true
"[!a]" 62 0 true
"[^a]" 62 0 true
"[]]" 5d 0 true
"[a-]" 2d 0 true
PHP Warning:  fnmatch(): Pattern exceeds the maximum allowed length of 4096 characters in %s on line 18
bool(false)
PHP Warning:  fnmatch(): Filename exceeds the maximum allowed length of 4096 characters in %s on line 19
bool(false)
bool(true)
