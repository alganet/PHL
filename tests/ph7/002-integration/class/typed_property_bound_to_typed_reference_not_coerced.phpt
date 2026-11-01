--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A typed property bound to a reference another typed property holds is not coerced
--FILE--
<?php
class S { function __toString(): string { return "s"; } }
class A {
    public int $i = 5;
    public string $s = "7";
    public float $f = 1.5;
    public bool $b = true;
    public ?S $o = null;
    public string|int $u = "9";
    public int $un;
    public int|float $nf = 2;
    public string $so = "x";
}
$a = new A;
$t = function ($c) use ($a) { try { $c($a); echo "bound\n"; } catch (TypeError $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } };
$t(function ($a) { $a->s = &$a->i; });
$t(function ($a) { $a->i = &$a->s; });
$t(function ($a) { $a->f = &$a->i; });
$t(function ($a) { $a->i = &$a->b; });
$t(function ($a) { $a->un = &$a->b; });
try { var_dump($a->un); } catch (Error $e) { echo $e->getMessage(), "\n"; }
$t(function ($a) { $a->u = &$a->i; });
$t(function ($a) { $a->nf = &$a->i; });
$a->o = new S;
$t(function ($a) { $a->so = &$a->o; });
$t(function ($a) { $a->i = &$a->o; });

class Registry {
    public static int $count = 0;
    public static string $name = "5";
}
function &cell() {
    static $c = "5";
    return $c;
}
Registry::$name = &cell();
try {
    Registry::$count = &Registry::$name;
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
var_dump(Registry::$count, Registry::$name);
--EXPECT--
TypeError: Reference with value of type int held by property A::$i of type int is not compatible with property A::$s of type string
TypeError: Reference with value of type string held by property A::$s of type string is not compatible with property A::$i of type int
TypeError: Reference with value of type int held by property A::$i of type int is not compatible with property A::$f of type float
TypeError: Reference with value of type bool held by property A::$b of type bool is not compatible with property A::$i of type int
TypeError: Reference with value of type bool held by property A::$b of type bool is not compatible with property A::$un of type int
Typed property A::$un must not be accessed before initialization
bound
bound
TypeError: Reference with value of type S held by property A::$o of type ?S is not compatible with property A::$so of type string
TypeError: Cannot assign S to property A::$i of type int
Reference with value of type string held by property Registry::$name of type string is not compatible with property Registry::$count of type int
int(0)
string(1) "5"
