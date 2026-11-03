--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ini_set() refuses an array, an object or a resource as the value, in php's own words
--FILE--
<?php
$fp = fopen('php://memory', 'r');
$o = new class { function __toString() { return '9'; } };
foreach ([[], new stdClass, $o, $fp, 1.5, true, null, 7] as $v) {
    try { var_dump(ini_set('user_agent', $v), ini_get('user_agent')); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
}
foreach ([[], $o] as $v) { try { var_dump(ini_alter('user_agent', $v)); } catch (TypeError $e) { echo $e->getMessage(), "\n"; } }
echo new ReflectionFunction('ini_set'), (string)(new ReflectionFunction('ini_set'))->getParameters()[1]->getType(), "\n";
try { ini_set([], 1); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
try { ini_set('user_agent'); } catch (ArgumentCountError $e) { echo $e->getMessage(), "\n"; }
var_dump(ini_set(value: 'v', option: 'user_agent'), ini_get('user_agent'));
--EXPECT--
ini_set(): Argument #2 ($value) must be of type string|int|float|bool|null
ini_set(): Argument #2 ($value) must be of type string|int|float|bool|null
ini_set(): Argument #2 ($value) must be of type string|int|float|bool|null
ini_set(): Argument #2 ($value) must be of type string|int|float|bool|null
string(0) ""
string(3) "1.5"
string(3) "1.5"
string(1) "1"
string(1) "1"
string(0) ""
string(0) ""
string(1) "7"
ini_alter(): Argument #2 ($value) must be of type string|int|float|bool|null
ini_alter(): Argument #2 ($value) must be of type string|int|float|bool|null
Function [ <internal:standard> function ini_set ] {

  - Parameters [2] {
    Parameter #0 [ <required> string $option ]
    Parameter #1 [ <required> string|int|float|bool|null $value ]
  }
  - Return [ string|false ]
}
string|int|float|bool|null
ini_set(): Argument #1 ($option) must be of type string, array given
ini_set() expects exactly 2 arguments, 1 given
string(1) "7"
string(1) "v"
