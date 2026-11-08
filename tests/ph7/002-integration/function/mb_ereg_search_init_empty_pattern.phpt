--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_ereg_search_init() refuses an empty pattern before it reads the options; the other matchers do not
--FILE--
<?php
function t($f) { try { var_dump($f()); } catch (\Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
t(fn() => mb_ereg_search_init('abc', ''));
t(fn() => mb_ereg_search_init('abc', '', 'q'));
t(fn() => mb_ereg_search_init('abc', 'b'));
t(fn() => mb_ereg_search(''));
t(fn() => mb_ereg_search_pos(''));
t(fn() => mb_ereg_search_regs(''));
t(fn() => mb_ereg('', 'a'));
t(fn() => mb_eregi('', 'a'));
t(fn() => mb_ereg_replace('', 'x', 'ab'));
t(fn() => mb_eregi_replace('', 'x', 'ab'));
t(fn() => mb_ereg_replace_callback('', fn($m) => 'x', 'ab'));
t(fn() => mb_split('', 'ab'));
t(fn() => mb_ereg_match('', 'ab'));
--EXPECT--
ValueError: mb_ereg_search_init(): Argument #2 ($pattern) must not be empty
ValueError: mb_ereg_search_init(): Argument #2 ($pattern) must not be empty
bool(true)
bool(true)
array(2) {
  [0]=>
  int(0)
  [1]=>
  int(0)
}
array(1) {
  [0]=>
  string(0) ""
}
ValueError: mb_ereg(): Argument #1 ($pattern) must not be empty
ValueError: mb_eregi(): Argument #1 ($pattern) must not be empty
string(5) "xaxbx"
string(5) "xaxbx"
string(5) "xaxbx"
array(1) {
  [0]=>
  string(2) "ab"
}
bool(true)
