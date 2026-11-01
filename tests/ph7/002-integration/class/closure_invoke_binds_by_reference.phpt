--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Closure::__invoke binds by-reference parameters from the closure's own signature
--FILE--
<?php
$fill = function (&$slot, $value) {
    $slot = $value;
};
$fill->__invoke($first, "direct");
var_dump($first);

$many = function (&...$slots) {
    foreach ($slots as $i => &$slot) {
        $slot = $i;
    }
};
$many->__invoke($a, $b, $c);
var_dump([$a, $b, $c]);

$pair = [$fill, '__invoke'];
$pair($second, "pair");
var_dump($second);

$fcc = $fill->__invoke(...);
$fcc($third, "first-class");
var_dump($third);

$fill->__invoke(value: "named", slot: $fourth);
var_dump($fourth);

$fill->__invoke($bag['key'], "element");
var_dump($bag);

$sorter = sort(...);
$list = [3, 1, 2];
$sorter->__invoke($list);
echo implode(",", $list), "\n";
--EXPECT--
string(6) "direct"
array(3) {
  [0]=>
  int(0)
  [1]=>
  int(1)
  [2]=>
  int(2)
}
string(4) "pair"
string(11) "first-class"
string(5) "named"
array(1) {
  ["key"]=>
  string(7) "element"
}
1,2,3
