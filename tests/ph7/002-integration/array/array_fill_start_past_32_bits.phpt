--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_fill() keys past 32 bits, and a run that would pass PHP_INT_MAX
--FILE--
<?php
var_dump(array_fill(PHP_INT_MAX, 1, 'a'));
foreach ([[PHP_INT_MAX, 2], [PHP_INT_MAX - 1, 3]] as [$start, $n]) {
    try { var_dump(array_fill($start, $n, 'b')); } catch (\Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
}
var_dump(array_fill(PHP_INT_MAX - 1, 2, 'c'));
var_dump(array_fill(PHP_INT_MIN, 2, 'd'));
var_dump(array_fill(4294967296, 1, 'e'));
--EXPECT--
array(1) {
  [9223372036854775807]=>
  string(1) "a"
}
Error: Cannot add element to the array as the next element is already occupied
Error: Cannot add element to the array as the next element is already occupied
array(2) {
  [9223372036854775806]=>
  string(1) "c"
  [9223372036854775807]=>
  string(1) "c"
}
array(2) {
  [-9223372036854775808]=>
  string(1) "d"
  [-9223372036854775807]=>
  string(1) "d"
}
array(1) {
  [4294967296]=>
  string(1) "e"
}
