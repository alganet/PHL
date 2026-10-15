--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Reflection's export prints a default php could not fold as its expression
--DESCRIPTION--
php keeps a default naming a constant as an AST and Reflection's export prints
it the way zend_ast_export does: constants by name, `[K, 2]`, operators with
php's priorities and parentheses, a literal subtree folded (`K ** 2 ** 3` is
`K ** 8`, a literal array shows its keys), strings quoted php's way. A
property's engine constant is folded, a parameter's is not. The jump-shaped
operators (`&&`, `||`, `?:`, `??`) fold from a literal that decides them. An
instance property prints its value once the class resolves; a static, never.
--FILE--
<?php
const K = 1; const S = 'x';
enum E { case A; }
class P { const PX = 9; }
class C extends P {
    const X = 5;
    public $a = K + 1;
    public $b = (K + 1) * 2;
    public $c = K . 'str';
    public $d = [K => [S, 'a' => K]];
    public $e = -K;
    public $g = E::A;
    public $h = parent::PX;
    public $i = K ** 2 ** 3;
    public $j = [1, 2];
    public $k = K << 1 | 2;
    public $l = K === 1;
    public $m = 'it\'s ' . K;
    public $r = PHP_INT_MAX . K;
    public $t = "a\nb" . K;
    public $u = [K, [1, 2]];
    public $v = 1.0 + K;
    public $n = [K, [K, [K]]];
    public $o = 1.5 + K;
}
foreach ((new ReflectionClass('C'))->getProperties() as $p) { if ($p->class === 'C') echo $p; }
function f($a = K + 1, $b = [K, 'k' => S], $c = C::X * 2, $d = E::A, $e = new ArrayObject(), $f = PHP_EOL . K) {}
echo new ReflectionFunction('f');
function g($a = PHP_INT_MAX . K, $b = PHP_EOL) {}
echo new ReflectionFunction('g');
class C2 {
    public $a = K;
    public static $s = K;
    public $b = 1 + 2;
    public $c = self::X;
    public $d = PHP_INT_MAX;
    public $e = [K, 2];
    const X = 5;
}
echo new ReflectionProperty('C2', 'a');
echo new ReflectionProperty('C2', 's');
echo new ReflectionProperty('C2', 'b');
echo new ReflectionProperty('C2', 'c');
echo new ReflectionProperty('C2', 'd');
echo new ReflectionProperty('C2', 'e');
new C2; $x = C2::$s;
echo "-- after resolving\n";
echo new ReflectionProperty('C2', 'a');
echo new ReflectionProperty('C2', 's');
echo new ReflectionProperty('C2', 'c');
class C3 {
    public $a = 0 && K;
    public $b = 1 || K;
    public $c = K && 1;
    public $d = 1 && K;
    public $e = null ?? K;
    public $f = K ?? 2;
    public $g = K ?: 3;
    public $h = 0 ?: K;
    public $i = (K ? 1 : 2) + 1;
    public $j = K ? [K] : null;
    public $k = K ? (K ? 1 : 2) : 3;
    public $l = 1 ? K : 2;
    public $m = [K ?? 0, K && K];
    public $n = !(K || 0);
    public $o = K === 1 ? 'y' : 'n';
}
foreach ((new ReflectionClass('C3'))->getProperties() as $p) echo $p;
function f3($a = K ? 1 : 2, $b = K ?? 0, $c = 0 || K) {}
echo new ReflectionFunction('f3');
--EXPECTF--
Property [ public $a = K + 1 ]
Property [ public $b = (K + 1) * 2 ]
Property [ public $c = K . 'str' ]
Property [ public $d = [K => [S, 'a' => K]] ]
Property [ public $e = -K ]
Property [ public $g = E::A ]
Property [ public $h = parent::PX ]
Property [ public $i = K ** 8 ]
Property [ public $j = [1, 2] ]
Property [ public $k = K << 1 | 2 ]
Property [ public $l = K === 1 ]
Property [ public $m = 'it\'s ' . K ]
Property [ public $r = 9223372036854775807 . K ]
Property [ public $t = "a\nb" . K ]
Property [ public $u = [K, [0 => 1, 1 => 2]] ]
Property [ public $v = 1.0 + K ]
Property [ public $n = [K, [K, [K]]] ]
Property [ public $o = 1.5 + K ]
Function [ <user> function f ] {
  @@ %s 27 - 27

  - Parameters [6] {
    Parameter #0 [ <optional> $a = K + 1 ]
    Parameter #1 [ <optional> $b = [K, 'k' => S] ]
    Parameter #2 [ <optional> $c = C::X * 2 ]
    Parameter #3 [ <optional> $d = E::A ]
    Parameter #4 [ <optional> $e = new \ArrayObject() ]
    Parameter #5 [ <optional> $f = PHP_EOL . K ]
  }
}
Function [ <user> function g ] {
  @@ %s 29 - 29

  - Parameters [2] {
    Parameter #0 [ <optional> $a = PHP_INT_MAX . K ]
    Parameter #1 [ <optional> $b = PHP_EOL ]
  }
}
Property [ public $a = K ]
Property [ public static $s = K ]
Property [ public $b = 3 ]
Property [ public $c = self::X ]
Property [ public $d = 9223372036854775807 ]
Property [ public $e = [K, 2] ]
-- after resolving
Property [ public $a = 1 ]
Property [ public static $s = K ]
Property [ public $c = 5 ]
Property [ public $a = false ]
Property [ public $b = true ]
Property [ public $c = K && 1 ]
Property [ public $d = 1 && K ]
Property [ public $e = K ]
Property [ public $f = K ?? 2 ]
Property [ public $g = K ?: 3 ]
Property [ public $h = K ]
Property [ public $i = (K ? 1 : 2) + 1 ]
Property [ public $j = K ? [K] : null ]
Property [ public $k = K ? (K ? 1 : 2) : 3 ]
Property [ public $l = K ]
Property [ public $m = [K ?? 0, K && K] ]
Property [ public $n = !(K || 0) ]
Property [ public $o = K === 1 ? 'y' : 'n' ]
Function [ <user> function f3 ] {
  @@ %s 69 - 69

  - Parameters [3] {
    Parameter #0 [ <optional> $a = K ? 1 : 2 ]
    Parameter #1 [ <optional> $b = K ?? 0 ]
    Parameter #2 [ <optional> $c = 0 || K ]
  }
}
