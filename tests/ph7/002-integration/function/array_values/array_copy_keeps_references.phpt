--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_values(), array_combine(), array_map(null) and iterator_to_array() keep references
--DESCRIPTION--
php's array builtins that build their answer from the elements of an array copy
each element as an array copy does, so an element that is a reference stays one:
`array_values(['k' => &$x])[0]` is `&$x`, and a write through it reaches $x.
array_merge() and array_slice() already kept it; these four took a value copy.
An element array_combine() writes twice under one key is REPLACED by the second
value, so a reference the first one held is let go, not written through, and the
keys given to it are not converted in place.
--FILE--
<?php
/* An array builtin that builds its answer from the elements keeps an element's
 * REFERENCE, as php's own copy of an array does: array_values(), array_combine()
 * (its values' side), array_map() with a null callback over one array, and
 * iterator_to_array() over an array. */
$x = 1;
$a = ['k' => &$x, 'j' => 2];
$v = array_values($a);
$c = array_combine(['1', '01', 1.5, null, true], [&$x, 2, 3, 4, 5]);
$m = array_map(null, $a);
$i = iterator_to_array($a);
$iv = iterator_to_array($a, false);
$x = 99;
var_dump($v, $c, $m, $i, $iv);
echo "writing through the copy reaches the variable:\n";
$v[0] = 'via values';
var_dump($x);
$c[1] = 'via combine';
var_dump($x);
echo "a value-only element stays a value:\n";
$plain = [1, 2];
$pv = array_values($plain);
$pv[0] = 'changed';
var_dump($plain[0]);
echo "a self-referencing element stays one:\n";
$s = [0];
$s[1] = &$s;
$sv = array_values($s);
var_dump(count($sv[1]), $sv[1][1] === $s);
echo "the keys given are not converted:\n";
$k = ['1', 1.5, null];
array_combine($k, [1, 2, 3]);
var_dump($k);
?>
--EXPECT--
array(2) {
  [0]=>
  &int(99)
  [1]=>
  int(2)
}
array(4) {
  [1]=>
  int(5)
  ["01"]=>
  int(2)
  ["1.5"]=>
  int(3)
  [""]=>
  int(4)
}
array(2) {
  ["k"]=>
  &int(99)
  ["j"]=>
  int(2)
}
array(2) {
  ["k"]=>
  &int(99)
  ["j"]=>
  int(2)
}
array(2) {
  [0]=>
  &int(99)
  [1]=>
  int(2)
}
writing through the copy reaches the variable:
string(10) "via values"
string(10) "via values"
a value-only element stays a value:
int(1)
a self-referencing element stays one:
int(2)
bool(true)
the keys given are not converted:
array(3) {
  [0]=>
  string(1) "1"
  [1]=>
  float(1.5)
  [2]=>
  NULL
}
