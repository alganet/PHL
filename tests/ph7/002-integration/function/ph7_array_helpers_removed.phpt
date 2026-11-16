--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7's array_copy/array_erase/array_same are gone: a program may declare them
--FILE--
<?php
// php has no array_copy(), array_erase() or array_same(); PH7's are gone, so a
// program may declare those names.
$names = ['array_copy', 'array_erase', 'array_same'];
foreach ($names as $n) {
    echo $n, ': ', var_export(function_exists($n), true), "\n";
}
if (!function_exists('array_copy')) { function array_copy(array $a) { return $a; } }
var_dump(array_copy([1, 2]));
var_dump(array_values(array_intersect($names, get_defined_functions()['internal'])));
--EXPECT--
array_copy: false
array_erase: false
array_same: false
array(2) {
  [0]=>
  int(1)
  [1]=>
  int(2)
}
array(0) {
}
