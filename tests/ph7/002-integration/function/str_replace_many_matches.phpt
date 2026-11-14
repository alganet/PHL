--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
str_replace() over a long subject with many matches
--DESCRIPTION--
Each search term is one pass over the text into a fresh buffer, resuming after
each match (editing in place moved the whole tail at every match, which made a
subject with many matches quadratic); the answers, counts included, are the
same, and a replacement is never searched again by the same term.
--FILE--
<?php
$s = str_repeat("abcé", 60000);
$c = 0;
var_dump(strlen(str_replace('a', 'bb', $s, $c)), $c);
var_dump(strlen(str_replace(['a', 'b', 'é'], ['b', 'cc', ''], $s, $c)), $c);
var_dump(strlen(str_ireplace('C', 'aaa', $s, $c)), $c, substr(str_ireplace('C', 'aaa', $s), 0, 12));
var_dump(str_replace('a', 'aa', 'aaa'), str_replace('aa', 'a', 'aaaaa'), str_replace(['a', 'aa'], ['aa', 'x'], 'aa'));
$r = str_replace('é', 'e', [$s, 'k' => 'é-é'], $c);
var_dump(strlen($r[0]), $r['k'], $c);
?>
--EXPECT--
int(360000)
int(60000)
int(300000)
int(240000)
int(420000)
int(60000)
string(12) "abaaaéabaaa"
string(6) "aaaaaa"
string(3) "aaa"
string(2) "xx"
int(240000)
string(3) "e-e"
int(60002)
