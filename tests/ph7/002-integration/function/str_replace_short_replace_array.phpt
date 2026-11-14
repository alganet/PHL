--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
str_replace() with fewer replacements than search terms: the rest are ""
--FILE--
<?php
var_dump(str_replace(['a', 'b', 'c', 'd'], ['1'], 'abcdabcd', $n), $n);
var_dump(str_replace(['a', 'b', 'c'], ['X', 'Y'], 'abcabc'));
var_dump(str_ireplace(['É', 'b', 'x'], ['é'], 'éÉBÉxÉAbÉxéé', $n), $n);
var_dump(str_replace(['ba', 'A', 'a'], ['aa'], 'abxAxBÉAÉx'));
var_dump(str_replace(['a', 'b', 'c'], [], 'abc'), str_replace(['a', '', 'c', 'd'], ['1', '2'], 'abcd'));
var_dump(str_replace(['a', 'b', 'c'], ['1'], ['abc', 'k' => 'cba'], $n), $n);
?>
--EXPECT--
string(2) "11"
int(8)
string(4) "XYXY"
string(15) "ééééAééé"
int(8)
string(9) "bxxBÉÉx"
string(0) ""
string(2) "1b"
array(2) {
  [0]=>
  string(1) "1"
  ["k"]=>
  string(1) "1"
}
int(6)
