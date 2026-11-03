--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_replace_recursive() keeps the caller's references and refuses a cycle
--FILE--
<?php
function t($r) { echo json_encode($r), "\n"; }
$one = [1, 'x' => [2]]; $two = [42, 'x' => [3, 4]];
$a1 = ['k' => &$one]; $a2 = ['k' => &$two];
t(array_replace_recursive($a1, $a2));
t([$one, $two]);
$cycle = []; $cycle[] = &$cycle;
try { t(array_replace_recursive([[[[]]]], $cycle)); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
$s = ['p' => 1]; $s['self'] = &$s;
try { t(array_replace_recursive(['self' => ['self' => []]], $s)); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
$r = array_replace_recursive($s, ['self' => ['p' => 2]]);
var_dump($r['p'], $r['self']['p'], $s['p']);
t(array_replace_recursive([1, [2, 3], 'a' => ['b' => 1]], [9, [1 => 8], 'a' => 'flat'], ['a' => ['c' => 2]]));
t(array_replace_recursive(['a' => [1]], ['a' => (object)['q' => 1]]));
$ref = 5; $x = array_replace_recursive(['a' => 1], ['a' => &$ref]); $ref = 6; var_dump($x);
$y = 7; $z = array_replace_recursive(['a' => &$y, 'b' => [&$y]], ['a' => 8, 'b' => [9]]); var_dump($y, $z);
--EXPECT--
{"k":{"0":42,"x":[3,4]}}
[{"0":1,"x":[2]},{"0":42,"x":[3,4]}]
Error: Recursion detected
Error: Recursion detected
int(1)
int(2)
int(1)
{"0":9,"1":[2,8],"a":{"c":2}}
{"a":{"q":1}}
array(1) {
  ["a"]=>
  &int(6)
}
int(7)
array(2) {
  ["a"]=>
  int(8)
  ["b"]=>
  array(1) {
    [0]=>
    int(9)
  }
}
