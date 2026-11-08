--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Reflection prints a property default that evaluated to an object as object(Class), and an unevaluated one as its expression
--FILE--
<?php
class C {
    public stdClass $a = FOO;
    public static $s = FOO;
    const K = FOO;
    function m($p = FOO, $q = new stdClass) {}
}
define('FOO', new stdClass);
$rp = new ReflectionProperty(C::class, 'a'); echo $rp;
$rs = new ReflectionProperty(C::class, 's'); echo $rs;
echo new ReflectionClassConstant(C::class, 'K');
echo (new ReflectionMethod(C::class, 'm'))->getParameters()[0], "\n";
echo (new ReflectionMethod(C::class, 'm'))->getParameters()[1], "\n";
new C;
echo "-- after\n";
$rp = new ReflectionProperty(C::class, 'a'); echo $rp;
$rs = new ReflectionProperty(C::class, 's'); echo $rs;
echo new ReflectionClassConstant(C::class, 'K');
var_dump(C::K);
echo new ReflectionClassConstant(C::class, 'K');
echo (new ReflectionMethod(C::class, 'm'))->getParameters()[0], "\n";
class D { public array $arr = [BAR, 1, 'k' => BAR]; public $e = E::One; public $n = null; }
enum E { case One; }
define('BAR', new ArrayObject([]));
new D;
echo new ReflectionProperty(D::class, 'arr');
echo new ReflectionProperty(D::class, 'e');
echo new ReflectionProperty(D::class, 'n');
--EXPECT--
Property [ public stdClass $a = FOO ]
Property [ public static $s = FOO ]
Constant [ public stdClass K ] { Object }
Parameter #0 [ <optional> $p = FOO ]
Parameter #1 [ <optional> $q = new \stdClass() ]
-- after
Property [ public stdClass $a = object(stdClass) ]
Property [ public static $s = FOO ]
Constant [ public stdClass K ] { Object }
object(stdClass)#1 (0) {
}
Constant [ public stdClass K ] { Object }
Parameter #0 [ <optional> $p = FOO ]
Property [ public array $arr = [0 => object(ArrayObject), 1 => 1, 'k' => object(ArrayObject)] ]
Property [ public $e = E::One ]
Property [ public $n = NULL ]
