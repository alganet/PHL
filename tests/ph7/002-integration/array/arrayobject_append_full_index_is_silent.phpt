--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ArrayObject and ArrayIterator drop an append past a full index in silence
--FILE--
<?php
$o = new ArrayObject([PHP_INT_MAX => 1]);
$o[] = 2;
$o->append(3);
$o->offsetSet(null, 4);
var_dump(count($o), $o->getArrayCopy());
$i = new ArrayIterator([PHP_INT_MAX => "a"]);
$i[] = "b";
$i->append("c");
var_dump(count($i));
// a keyed write still lands
$o["k"] = 5;
var_dump(count($o));
// a plain array still refuses
$a = [PHP_INT_MAX => 1];
try {
    $a[] = 2;
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECT--
int(1)
array(1) {
  [9223372036854775807]=>
  int(1)
}
int(1)
int(2)
Cannot add element to the array as the next element is already occupied
