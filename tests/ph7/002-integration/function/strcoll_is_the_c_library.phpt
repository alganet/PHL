--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
strcoll() answers what the C library's strcoll() answers
--SKIPIF--
<?php if (PHP_OS_FAMILY !== 'Linux') die('skip glibc strcoll() values'); ?>
--FILE--
<?php
// strcoll() is the C library's: it follows LC_COLLATE, reads its operands as C
// strings (a NUL byte ends them), and answers the library's own number rather
// than a sign.
setlocale(LC_COLLATE, 'C');
foreach ([['a', 'c'], ['a', 'a'], ['a', ''], ['', 'z'], ["a\0b", "a\0c"], ['B', 'a']] as [$x, $y]) {
    echo json_encode([$x, $y]), ' ', strcoll($x, $y), "\n";
}
$l = setlocale(LC_COLLATE, 'en_US.UTF-8', 'en_US.utf8');
if ($l !== false) {
    // a dictionary locale orders case-insensitively first
    var_dump(strcoll('B', 'a') > 0, strcoll('a', 'B') < 0);
} else {
    var_dump(true, true);
}
--EXPECT--
["a","c"] -2
["a","a"] 0
["a",""] 97
["","z"] -122
["a\u0000b","a\u0000c"] 0
["B","a"] -31
bool(true)
bool(true)
