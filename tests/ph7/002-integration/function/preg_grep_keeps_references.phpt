--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
preg_grep keeps a referenced element as the same reference
--FILE--
<?php
// preg_grep() keeps an element exactly as the input holds it: a referenced
// element comes back as the same reference, so a later write through the
// reference shows in the result, while a plain element is a copy. Keys are
// kept either way, and PREG_GREP_INVERT keeps references the same.
$plain = 'apple';
$shared = 'banana';
$in = ['k1' => &$shared, 'k2' => $plain, 7 => 'cherry', 9 => 42];
$hits = preg_grep('/an|ch/', $in);
$miss = preg_grep('/zz/', $in, PREG_GREP_INVERT);
$shared = 'bandana';
$plain = 'apricot';
var_dump($hits, $miss);
$hits['k1'] = 'changed';
var_dump($in['k1'], $shared);
--EXPECT--
array(2) {
  ["k1"]=>
  &string(7) "bandana"
  [7]=>
  string(6) "cherry"
}
array(4) {
  ["k1"]=>
  &string(7) "bandana"
  ["k2"]=>
  string(5) "apple"
  [7]=>
  string(6) "cherry"
  [9]=>
  int(42)
}
string(7) "changed"
string(7) "changed"
