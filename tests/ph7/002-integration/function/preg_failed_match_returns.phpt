--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A failed PCRE match answers false/NULL per function, not the no-match result
--FILE--
<?php
// A match that FAILS (a backtrack limit, bad UTF-8) is not "no match": php
// answers false from preg_match/_all and preg_split, NULL from the replace
// family (an array subject loses that element), and preg_grep stops there.
$s = str_repeat('foobar ', 20);
$re = '/(?:\D+|<\d+>)*[!?]/';
var_dump(preg_match($re, $s, $m), $m, preg_last_error());
var_dump(preg_match_all($re, $s, $m), $m, preg_last_error());
var_dump(preg_replace($re, 'x', $s), preg_last_error());
var_dump(preg_replace($re, 'x', [$s, 'ok!']), preg_last_error());
var_dump(preg_replace_callback($re, fn($m) => 'x', $s), preg_last_error());
var_dump(preg_split($re, $s), preg_last_error());
var_dump(preg_grep($re, [$s, 'a!']), preg_last_error());
var_dump(preg_filter($re, 'x', $s), preg_last_error());
var_dump(preg_match('/a/', 'a'), preg_last_error());
var_dump(preg_replace_callback_array([$re => fn($m) => 'x', '/o/' => fn($m) => '0'], [$s, 'foo!'], -1, $c), $c, preg_last_error());
var_dump(preg_replace([$re, '/o/'], ['x', '0'], ['k' => $s, 'j' => 'foo!'], -1, $c), $c, preg_last_error());
var_dump(preg_replace_callback($re, fn($m) => 'x', ['a' => 'foo!', 'b' => $s], -1, $c), $c, preg_last_error());
var_dump(preg_filter([$re], 'x', ['a' => 'foo!', 'b' => $s]), preg_last_error());
var_dump(preg_split($re, 'ab!cd'), preg_last_error());
$b = "a\xffb";
var_dump(preg_match('/a/u', $b), preg_last_error());
var_dump(preg_match_all('/a/u', $b, $m), $m, preg_last_error());
var_dump(preg_replace('/a/u', 'x', $b), preg_last_error());
var_dump(preg_replace('/a/u', 'x', ['k' => $b, 'j' => 'aa']), preg_last_error());
var_dump(preg_replace_callback('/a/u', fn($m) => 'x', $b), preg_last_error());
var_dump(preg_split('/a/u', $b), preg_last_error());
var_dump(preg_grep('/a/u', ['ok' => 'a', 'bad' => $b, 'later' => 'a']), preg_last_error());
var_dump(preg_match('/a/u', "aa", $m, 0, 1), preg_match('/./u', "\xc3\xa9", $m, 0, 1), preg_last_error());
--EXPECT--
bool(false)
array(0) {
}
int(2)
bool(false)
array(1) {
  [0]=>
  array(0) {
  }
}
int(2)
NULL
int(2)
array(1) {
  [1]=>
  string(1) "x"
}
int(0)
NULL
int(2)
bool(false)
int(2)
array(0) {
}
int(2)
NULL
int(2)
int(1)
int(0)
array(1) {
  [1]=>
  string(1) "x"
}
int(1)
int(0)
array(1) {
  ["j"]=>
  string(1) "x"
}
int(1)
int(0)
array(1) {
  ["a"]=>
  string(1) "x"
}
int(1)
int(2)
array(1) {
  ["a"]=>
  string(1) "x"
}
int(2)
array(2) {
  [0]=>
  string(0) ""
  [1]=>
  string(2) "cd"
}
int(0)
bool(false)
int(4)
bool(false)
array(1) {
  [0]=>
  array(0) {
  }
}
int(4)
NULL
int(4)
array(1) {
  ["j"]=>
  string(2) "xx"
}
int(0)
NULL
int(4)
bool(false)
int(4)
array(1) {
  ["ok"]=>
  string(1) "a"
}
int(4)
int(1)
bool(false)
int(5)
