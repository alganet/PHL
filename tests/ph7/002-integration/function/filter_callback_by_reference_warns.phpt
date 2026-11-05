--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference FILTER_CALLBACK callable is warned about and still called
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
// A FILTER_CALLBACK callable that takes its value by reference is still
// called -- php warns, hands it a copy, and keeps what it returns.
function shout(&$v) {
    $v = 'overwritten';
    return 'called';
}
$input = 'keep me';
var_dump(filter_var($input, FILTER_CALLBACK, ['options' => 'shout']));
var_dump($input);

$data = ['a' => 'one', 'b' => 'two'];
var_dump(filter_var_array($data, ['a' => ['filter' => FILTER_CALLBACK, 'options' => 'shout']]));
var_dump($data);
--EXPECTF--

Warning: shout(): Argument #1 ($v) must be passed by reference, value given in %s on line 9
string(6) "called"
string(7) "keep me"

Warning: shout(): Argument #1 ($v) must be passed by reference, value given in %s on line 13
array(1) {
  ["a"]=>
  string(6) "called"
}
array(2) {
  ["a"]=>
  string(3) "one"
  ["b"]=>
  string(3) "two"
}
