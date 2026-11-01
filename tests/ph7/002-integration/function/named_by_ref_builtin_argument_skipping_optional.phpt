--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A named by-reference argument to a builtin binds by its name, past skipped parameters
--FILE--
<?php
is_callable('strlen', callable_name: $name);
var_dump($name);

str_replace('a', 'b', 'banana', count: $count);
var_dump($count);

similar_text('World', 'Word', percent: $percent);
var_dump(round($percent, 2));

preg_match_all('/an/', 'banana', flags: PREG_SET_ORDER, matches: $sets);
var_dump(count($sets));

$into = [];
preg_match('/(n)a/', 'banana', matches: $into['first']);
var_dump($into);

$box = new stdClass;
str_replace('n', 'm', 'banana', count: $box->replaced);
var_dump($box->replaced);
?>
--EXPECT--
string(6) "strlen"
int(3)
float(88.89)
int(2)
array(1) {
  ["first"]=>
  array(2) {
    [0]=>
    string(2) "na"
    [1]=>
    string(1) "n"
  }
}
int(2)
