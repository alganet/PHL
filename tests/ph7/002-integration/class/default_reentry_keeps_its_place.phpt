--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property default that instantiates its own class gives each object its properties once
--FILE--
<?php
// A property default that triggers the autoloader, which instantiates the same class
class B {
    public $a = A::C;
    public $b = 2;
    public $c = 3;
}
spl_autoload_register(function ($class) {
    class A { const C = 1; }
    $inner = new B();
    echo "inner has ", count(get_object_vars($inner)), " properties\n";
});
var_dump(new B());

// A __toString run by a default, instantiating the class it is building
class S {
    static $n = 0;
    function __toString(): string {
        if (++self::$n === 1) {
            echo "nested has ", count((array) new D()), " properties\n";
        }
        return 's';
    }
}
const S = new S();
class D {
    public $p = 1;
    public $q = 'x' . S;
    public $r = 3;
}
var_dump(new D(), S::$n);
?>
--EXPECT--
inner has 3 properties
object(B)#2 (3) {
  ["a"]=>
  int(1)
  ["b"]=>
  int(2)
  ["c"]=>
  int(3)
}
nested has 3 properties
object(D)#3 (3) {
  ["p"]=>
  int(1)
  ["q"]=>
  string(2) "xs"
  ["r"]=>
  int(3)
}
int(2)
