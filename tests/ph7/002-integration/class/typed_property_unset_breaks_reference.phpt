--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Unsetting a typed property breaks a reference to it
--FILE--
<?php
class A {
    public int $p = 42;
    private int $q = 1;
    public function breakOwn() {
        $x = &$this->q;
        unset($this->q);
        $x = "now a string";
        var_dump($x);
    }
}
$a = new A;
$x = &$a->p;
unset($a->p);
var_dump($x);
$x = "free of the int type";
var_dump($x);
try {
    var_dump($a->p);
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
$a->p = 7;
var_dump($a->p, $x);
$a->breakOwn();
--EXPECT--
int(42)
string(20) "free of the int type"
Typed property A::$p must not be accessed before initialization
int(7)
string(20) "free of the int type"
string(12) "now a string"
