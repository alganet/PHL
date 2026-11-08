--TEST--
CallbackFilterIterator hands a by-reference callback copies with php's warning
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=-1
--FILE--
<?php
$inner = new ArrayIterator(['a' => [1], 'b' => [2]]);
$it = new CallbackFilterIterator($inner, function (&$current, &$key) {
    $current[] = 'changed';
    $key = 'z';
    return true;
});
foreach ($it as $k => $v) {
    echo $k, ': ', json_encode($v), "\n";
}
var_dump($inner->getArrayCopy());
--EXPECTF--

Warning: {closure:%s:3}(): Argument #1 ($current) must be passed by reference, value given in %s on line 8

Warning: {closure:%s:3}(): Argument #2 ($key) must be passed by reference, value given in %s on line 8
a: [1]

Warning: {closure:%s:3}(): Argument #1 ($current) must be passed by reference, value given in %s on line 8

Warning: {closure:%s:3}(): Argument #2 ($key) must be passed by reference, value given in %s on line 8
b: [2]
array(2) {
  ["a"]=>
  array(1) {
    [0]=>
    int(1)
  }
  ["b"]=>
  array(1) {
    [0]=>
    int(2)
  }
}
