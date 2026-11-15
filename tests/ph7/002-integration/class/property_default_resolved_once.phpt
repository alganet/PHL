--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class's property defaults are resolved by its first new and copied after
--INI--
error_reporting=-1
precision=14
--FILE--
<?php
// php resolves a class's defaults once (zend_update_class_constants) and
// copies the result into every later instance: a deprecation the default
// raises is raised once, an ini-dependent conversion keeps its first answer,
// and a closure default is one object shared by all. A default that throws
// stays unresolved and throws again at the next new.
set_error_handler(function ($no, $str) { echo "diag: $str\n"; return true; });
const K = 1;
class A {
    public $x = [E_STRICT, 1];
    public $q = 0.1 . K;
    public $f = static function () { return 'f'; };
}
class B extends A { public $b = PHP_INT_SIZE . K; }
ini_set('precision', 17);
echo "first\n"; $a = new A;
ini_set('precision', 14);
echo "second\n"; $b = new A;
echo $a->q, ' ', $b->q, ' ', var_export($a->f === $b->f, true), "\n";
$b->x[] = 2; echo count($a->x), count($b->x), count((new A)->x), "\n";
echo "child\n"; $c = new B; $d = new B;
echo $c->q, ' ', $c->b, ' ', var_export($c->f === $a->f, true), "\n";
class U { public $u = UNDEF_CONST; }
for ($i = 0; $i < 2; $i++) {
    try { new U; } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
}
class T { public int $t = K . 'x'; }
for ($i = 0; $i < 2; $i++) {
    try { new T; } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
}
?>
--EXPECT--
first
diag: Constant E_STRICT is deprecated since 8.4, the error level was removed
second
0.100000000000000011 0.100000000000000011 true
232
child
diag: Constant E_STRICT is deprecated since 8.4, the error level was removed
0.11 81 false
Error: Undefined constant "UNDEF_CONST"
Error: Undefined constant "UNDEF_CONST"
Cannot assign string to property T::$t of type int
Cannot assign string to property T::$t of type int
