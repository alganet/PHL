--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A new object takes its handle after its class's default values resolved
--FILE--
<?php
class B {
    public $prop = A::C;
}
spl_autoload_register(function ($class) {
    class A { const C = "a"; }
    $made = new stdClass;
    echo "the loader's object is #", spl_object_id($made), "\n";
    $GLOBALS['keep'] = $made;
});

$b = new B();
echo "B is #", spl_object_id($b), "\n";
var_dump($b);
?>
--EXPECT--
the loader's object is #2
B is #3
object(B)#3 (1) {
  ["prop"]=>
  string(1) "a"
}
