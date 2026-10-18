--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
pcre.backtrack_limit and pcre.recursion_limit bound every preg_* match
--INI--
pcre.jit=0
--FILE--
<?php
// pcre.backtrack_limit and pcre.recursion_limit are the match limits every
// preg_* call runs under (the recursion one only without JIT), read per call.
var_dump(ini_get('pcre.backtrack_limit'), ini_get('pcre.recursion_limit'), ini_get('pcre.jit'));
$s = str_repeat('foobar ', 3); $re = '/(?:\D+|<\d+>)*[!?]/';
var_dump(preg_match($re, $s), preg_last_error_msg());
ini_set('pcre.backtrack_limit', '50');
var_dump(preg_match($re, $s), preg_last_error_msg());
ini_restore('pcre.backtrack_limit');
var_dump(preg_match($re, $s), preg_last_error_msg(), ini_get_all('pcre'));
$s = str_repeat('foobar ', 20);
$re = '/(?:\D+|<\d+>)*[!?]/';
foreach (['1000000', '1000', '10'] as $lim) {
    ini_set('pcre.backtrack_limit', $lim);
    var_dump(preg_match($re, $s), preg_last_error(), preg_last_error_msg());
}
ini_set('pcre.backtrack_limit', '1000000');
ini_set('pcre.recursion_limit', '5');
var_dump(preg_match($re, $s), preg_last_error(), preg_last_error_msg());
--EXPECT--
string(7) "1000000"
string(6) "100000"
string(1) "0"
bool(false)
string(25) "Backtrack limit exhausted"
bool(false)
string(25) "Backtrack limit exhausted"
bool(false)
string(25) "Backtrack limit exhausted"
array(3) {
  ["pcre.backtrack_limit"]=>
  array(3) {
    ["global_value"]=>
    string(7) "1000000"
    ["local_value"]=>
    string(7) "1000000"
    ["access"]=>
    int(7)
  }
  ["pcre.jit"]=>
  array(3) {
    ["global_value"]=>
    string(1) "0"
    ["local_value"]=>
    string(1) "0"
    ["access"]=>
    int(7)
  }
  ["pcre.recursion_limit"]=>
  array(3) {
    ["global_value"]=>
    string(6) "100000"
    ["local_value"]=>
    string(6) "100000"
    ["access"]=>
    int(7)
  }
}
bool(false)
int(2)
string(25) "Backtrack limit exhausted"
bool(false)
int(2)
string(25) "Backtrack limit exhausted"
bool(false)
int(2)
string(25) "Backtrack limit exhausted"
bool(false)
int(3)
string(25) "Recursion limit exhausted"
