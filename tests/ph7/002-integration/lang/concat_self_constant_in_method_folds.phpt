--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Inside its own methods, a class's constant read through self:: is substituted at compile time
--DESCRIPTION--
While php compiles a class body it substitutes `self::C` (or the class's own
name) in a method with the constant that body has declared SO FAR -- a
private one included -- when its scope is known: a method's own body, an
enum's or an anonymous class's too. A closure or arrow function (bound later),
a function declared inside a method (no class), a trait's method, `static::`,
`parent::` and a constant inherited by a child stay to the run time.
--FILE--
<?php
class K {
    const C = 1.23456789;
    const D = self::C * 2;
    private const P = 3.456789123;
    function f() { return 'f' . self::C; }
    function g() { return 'g' . self::L; }
    function h() { return 'h' . K::C; }
    function d() { return 'd' . self::D; }
    function p() { return 'p' . self::P; }
    function s() { return 's' . static::C; }
    const L = 2.3456789;
    function l() { return 'l' . self::L; }
    function cl() { $f = function () { return 'cl' . self::C; }; return $f(); }
    function ar() { $f = fn() => 'ar' . self::C; return $f(); }
    static function st() { return 'st' . self::C; }
    function inner() { if (!function_exists('innerf')) { function innerf() { return 'in' . K::C; } } return innerf(); }
}
class Ch extends K { function c() { return 'c' . self::C . '|pa' . parent::C; } }
enum E { const C = 1.23456789; case A; function f() { return 'e' . self::C; } }
trait T { function t() { return 't' . self::C; } }
class UT { use T; const C = 2.3456789; }
ini_set('precision', '3');
$a = new class { const C = 4.56789123; function f() { return 'an' . self::C; } };
$k = new K;
echo $k->f(), '|', $k->g(), '|', $k->h(), '|', $k->d(), '|', $k->p(), '|', $k->s(), '|', $k->l(), '|', (new Ch)->c(), "\n";
echo $k->cl(), '|', $k->ar(), '|', K::st(), '|', $k->inner(), '|', E::A->f(), '|', (new UT)->t(), '|', $a->f(), "\n";
?>
--EXPECT--
f1.23456789|g2.35|h1.23456789|d2.46913578|p3.456789123|s1.23|l2.3456789|c1.23|pa1.23
cl1.23|ar1.23|st1.23456789|in1.23|e1.23456789|t2.35|an4.56789123