--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Reflection::getModifierNames() names a readonly class's flag
--FILE--
<?php
readonly class Point { public function __construct(public int $x = 0) {} }
$class = new ReflectionClass('Point');
var_dump($class->getModifiers() === ReflectionClass::IS_READONLY);
var_dump(Reflection::getModifierNames($class->getModifiers()));
var_dump(Reflection::getModifierNames(ReflectionClass::IS_FINAL | ReflectionClass::IS_READONLY));
var_dump(Reflection::getModifierNames((new ReflectionProperty('Point', 'x'))->getModifiers()));
?>
--EXPECT--
bool(true)
array(1) {
  [0]=>
  string(8) "readonly"
}
array(2) {
  [0]=>
  string(5) "final"
  [1]=>
  string(8) "readonly"
}
array(3) {
  [0]=>
  string(6) "public"
  [1]=>
  string(14) "protected(set)"
  [2]=>
  string(8) "readonly"
}
