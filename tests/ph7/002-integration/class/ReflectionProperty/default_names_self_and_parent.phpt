--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property default naming self:: or parent:: reflects outside its class
--DESCRIPTION--
Reflection evaluates a default the way instantiation does: self:: and parent::
in it name the class that declared the property, whatever scope the
Reflection call itself runs in.
--FILE--
<?php
class P { const PC = 'p'; }
class A extends P { const C = 1; public $e = self::C; public $f = [self::C, 2]; public static $s = parent::PC; public $g = A::C + 1; }
$r = new ReflectionClass('A');
var_dump($r->getProperty('e')->getDefaultValue(), $r->getProperty('s')->getDefaultValue(), $r->getProperty('g')->getDefaultValue());
var_dump($r->getDefaultProperties());
echo $r->getProperty('e'), "\n";
--EXPECT--
int(1)
string(1) "p"
int(2)
array(4) {
  ["s"]=>
  string(1) "p"
  ["e"]=>
  int(1)
  ["f"]=>
  array(2) {
    [0]=>
    int(1)
    [1]=>
    int(2)
  }
  ["g"]=>
  int(2)
}
Property [ public $e = 1 ]

