--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_class_vars() evaluates a property default in the class that declared it
--FILE--
<?php
class P { const PC = 'p'; protected $fromParent = self::PC; private $pp = [self::PC, 1]; }
class C extends P {
    const FOO = 1;
    public $x = self::FOO;
    public $y = parent::PC . self::class;
    public static $s = self::FOO + 1;
    private $priv = [self::FOO];
    function inside() { return get_class_vars(self::class); }
}
var_dump(get_class_vars('C'));
var_dump((new C)->inside());
var_dump(get_class_vars('P'));

--EXPECT--
array(3) {
  ["x"]=>
  int(1)
  ["y"]=>
  string(2) "pC"
  ["s"]=>
  int(2)
}
array(5) {
  ["x"]=>
  int(1)
  ["y"]=>
  string(2) "pC"
  ["priv"]=>
  array(1) {
    [0]=>
    int(1)
  }
  ["fromParent"]=>
  string(1) "p"
  ["s"]=>
  int(2)
}
array(0) {
}
