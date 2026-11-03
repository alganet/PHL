--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_flip() skips a float value even when it is integral (3400.0), and a bool, with the warning
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php flips string and int values only: a float is skipped with "Can only flip
 * string and integer values, entry skipped" whatever its value. This engine
 * flipped a float that carried an integer representation -- 3400.0 became the
 * key 3400 -- because it asked only whether one was there. */
$afsF = 3400.0;
var_dump(array_flip(['a' => $afsF, 'b' => 2.0, 'c' => 1.5, 'd' => true, 'e' => 7, 'f' => '8']));
var_dump(array_flip([5.0 + 0, (float)'9']));
?>
--EXPECTF--

Warning: array_flip(): Can only flip string and integer values, entry skipped in %s on line 7

Warning: array_flip(): Can only flip string and integer values, entry skipped in %s on line 7

Warning: array_flip(): Can only flip string and integer values, entry skipped in %s on line 7

Warning: array_flip(): Can only flip string and integer values, entry skipped in %s on line 7
array(2) {
  [7]=>
  string(1) "e"
  [8]=>
  string(1) "f"
}

Warning: array_flip(): Can only flip string and integer values, entry skipped in %s on line 8

Warning: array_flip(): Can only flip string and integer values, entry skipped in %s on line 8
array(0) {
}
