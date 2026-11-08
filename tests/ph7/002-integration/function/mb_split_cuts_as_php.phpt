--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_split() cuts at empty matches past its cursor, reads its limit as php does, and fails on a match at the very end
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function show($a) { echo json_encode($a), "\n"; }
show(mb_split('$', 'ab'));
show(mb_split('x*', 'éxa'));
show(mb_split('x*', 'axbxx'));
show(mb_split('^', "a\nb\nc"));
mb_regex_set_options('m'); show(mb_split('^', "a\nb\nc")); mb_regex_set_options('pr');
show(mb_split('b', 'abcb'));
show(mb_split('b', 'abcb', 2));
show(mb_split('b', 'abcb', 1));
show(mb_split('b', 'abcb', 0));
show(mb_split('b', 'abcb', -5));
show(mb_split('b', ''));
show(mb_split('', 'ab'));
show(mb_split('(?=b)', 'abab'));
show(mb_split('\b', 'ab cd'));
show(mb_split('.', 'é'));
show(mb_split('a|', 'bab'));
show(mb_split(',', 'a,b,'));
show(mb_split('(?<=a)', 'aaa'));
--EXPECTF--

Warning: mb_split(): mbregex search failure in mbsplit(): no support in this configuration in %s on line 3
false
["\u00e9","a"]
["a","b",""]
["a\nb\nc"]
["a\n","b\n","c"]
["a","c",""]
["a","cb"]
["abcb"]
["abcb"]
["a","c",""]
[""]
["ab"]
["a","ba","b"]

Warning: mb_split(): mbregex search failure in mbsplit(): no support in this configuration in %s on line 16
false
["",""]
["b","b"]
["a","b",""]
["a","aa"]
