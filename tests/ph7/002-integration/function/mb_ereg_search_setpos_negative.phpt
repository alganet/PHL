--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_ereg_search_setpos() counts a negative offset back from the end of the parked subject
--FILE--
<?php
function t($f) { try { var_dump($f()); } catch (\Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
t(fn() => mb_ereg_search_setpos(-1));
t(fn() => mb_ereg_search_setpos(7));
t(fn() => mb_ereg_search_getpos());
mb_ereg_search_init('abcdef', 'c|e');
foreach ([2, -1, -2, -6, -7, 6, 7, 0, PHP_INT_MIN] as $p) {
    echo "$p: "; t(fn() => mb_ereg_search_setpos($p)); t(fn() => mb_ereg_search_getpos());
}
mb_ereg_search_setpos(-4);
t(fn() => mb_ereg_search_pos());
--EXPECT--
ValueError: mb_ereg_search_setpos(): Argument #1 ($offset) is out of range
bool(true)
int(7)
2: bool(true)
int(2)
-1: bool(true)
int(5)
-2: bool(true)
int(4)
-6: bool(true)
int(0)
-7: ValueError: mb_ereg_search_setpos(): Argument #1 ($offset) is out of range
int(0)
6: bool(true)
int(6)
7: ValueError: mb_ereg_search_setpos(): Argument #1 ($offset) is out of range
int(6)
0: bool(true)
int(0)
-9223372036854775808: ValueError: mb_ereg_search_setpos(): Argument #1 ($offset) is out of range
int(0)
array(2) {
  [0]=>
  int(2)
  [1]=>
  int(1)
}
