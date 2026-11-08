--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Every mbregex option string starts at ruby syntax, so one without a syntax letter does not keep the last one
--FILE--
<?php
foreach (['m', 'mdi', 'x', 'xd', 'dx', 'mi', 'a', 'mad'] as $o) {
    try { mb_regex_set_options($o); } catch (\ValueError $e) { echo $e->getMessage(), "\n"; }
    var_dump(mb_regex_set_options());
}
mb_regex_set_options('d');
var_dump(mb_ereg_search_init('abab', 'b', 'i'));
var_dump(mb_ereg_search_pos());
var_dump(mb_ereg('b', 'b'));
mb_regex_set_options('ir');
try { var_dump(mb_ereg_search_pos()); } catch (\Error $e) { echo $e->getMessage(), "\n"; }
--EXPECT--
string(2) "mr"
string(3) "imd"
string(2) "xr"
string(2) "xd"
string(2) "xd"
string(3) "imr"
Option "a" is not supported
string(3) "imr"
Option "a" is not supported
string(3) "imr"
bool(true)
array(2) {
  [0]=>
  int(1)
  [1]=>
  int(1)
}
bool(true)
No pattern was provided
