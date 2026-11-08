--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The mbregex search forgets its pattern when it fails to compile or the same text is compiled under other options
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function t($f) { try { var_dump($f()); } catch (\Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
echo "-- 1 init with bad pattern\n";
t(fn() => mb_ereg_search_init('abc', '('));
t(fn() => mb_ereg_search());
echo "-- 2 search with bad pattern after good\n";
t(fn() => mb_ereg_search_init('abcb', 'b'));
t(fn() => mb_ereg_search());
t(fn() => mb_ereg_search('('));
t(fn() => mb_ereg_search());
t(fn() => mb_ereg_search_getregs());
echo "-- 3 eregi same text resets\n";
t(fn() => mb_ereg_search_init('abab', 'b'));
t(fn() => mb_ereg_search_pos());
t(fn() => mb_eregi('b', 'B'));
t(fn() => mb_ereg_search_getregs());
t(fn() => mb_ereg_search_getpos());
t(fn() => mb_ereg_search_pos());
echo "-- 4 mb_ereg same opts keeps\n";
t(fn() => mb_ereg_search_init('abab', 'b'));
t(fn() => mb_ereg_search_pos());
t(fn() => mb_ereg('b', 'b'));
t(fn() => mb_ereg_search_getregs());
t(fn() => mb_ereg_search_pos());
echo "-- 5 eregi then ereg back\n";
t(fn() => mb_ereg_search_init('abab', 'b', 'i'));
t(fn() => mb_ereg_search_pos());
t(fn() => mb_eregi('b', 'b'));
t(fn() => mb_ereg_search_pos());
t(fn() => mb_ereg('b', 'b'));
t(fn() => mb_ereg_search_pos());
echo "-- 6 other text no reset\n";
t(fn() => mb_ereg_search_init('abab', 'b'));
t(fn() => mb_ereg_search_pos());
t(fn() => mb_eregi('a', 'A'));
t(fn() => mb_ereg_search_pos());
echo "-- 7 split / replace / match same text\n";
t(fn() => mb_ereg_search_init('abab', 'b', 'x'));
t(fn() => mb_ereg_search_pos());
t(fn() => mb_split('b', 'abc'));
t(fn() => mb_ereg_search_pos());
t(fn() => mb_ereg_search_init('abab', 'b', 'x'));
t(fn() => mb_ereg_replace('b', 'c', 'abc'));
t(fn() => mb_ereg_search_pos());
t(fn() => mb_ereg_search_init('abab', 'b', 'x'));
t(fn() => mb_ereg_match('b', 'b'));
t(fn() => mb_ereg_search_pos());
echo "-- 8 syntax letter\n";
t(fn() => mb_ereg_search_init('abab', 'b', 'p'));
t(fn() => mb_ereg_search_pos());
t(fn() => mb_ereg('b', 'b'));
t(fn() => mb_ereg_search_pos());
--EXPECTF--
-- 1 init with bad pattern

Warning: mb_ereg_search_init(): mbregex compile err: end pattern with unmatched parenthesis in %s on line 4
bool(false)
Error: No pattern was provided
-- 2 search with bad pattern after good
bool(true)
bool(true)

Warning: mb_ereg_search(): mbregex compile err: end pattern with unmatched parenthesis in %s on line 9
bool(false)
Error: No pattern was provided
bool(false)
-- 3 eregi same text resets
bool(true)
array(2) {
  [0]=>
  int(1)
  [1]=>
  int(1)
}
bool(true)
bool(false)
int(2)
Error: No pattern was provided
-- 4 mb_ereg same opts keeps
bool(true)
array(2) {
  [0]=>
  int(1)
  [1]=>
  int(1)
}
bool(true)
array(1) {
  [0]=>
  string(1) "b"
}
array(2) {
  [0]=>
  int(3)
  [1]=>
  int(1)
}
-- 5 eregi then ereg back
bool(true)
array(2) {
  [0]=>
  int(1)
  [1]=>
  int(1)
}
bool(true)
Error: No pattern was provided
bool(true)
Error: No pattern was provided
-- 6 other text no reset
bool(true)
array(2) {
  [0]=>
  int(1)
  [1]=>
  int(1)
}
bool(true)
array(2) {
  [0]=>
  int(3)
  [1]=>
  int(1)
}
-- 7 split / replace / match same text
bool(true)
array(2) {
  [0]=>
  int(1)
  [1]=>
  int(1)
}
array(2) {
  [0]=>
  string(1) "a"
  [1]=>
  string(1) "c"
}
Error: No pattern was provided
bool(true)
string(3) "acc"
Error: No pattern was provided
bool(true)
bool(true)
Error: No pattern was provided
-- 8 syntax letter
bool(true)
array(2) {
  [0]=>
  int(1)
  [1]=>
  int(1)
}
bool(true)
array(2) {
  [0]=>
  int(3)
  [1]=>
  int(1)
}
