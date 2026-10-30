--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class resolving evaluates every class constant
--FILE--
<?php
function attempt(string $what, callable $f) {
    try { $f(); echo "$what: ok\n"; } catch (Throwable $e) { echo "$what: ", get_class($e), ": ", $e->getMessage(), "\n"; }
}
class A { const C = UNDEF_A; public $p = 1; public static $s = 1; static function m() { return 1; } }
attempt('A::class', fn() => A::class);
attempt('A::m()', fn() => A::m());
attempt('new A', fn() => new A);
attempt('new A again', fn() => new A);
attempt('A::$s', fn() => A::$s);
define('UNDEF_A', 5);
attempt('new A after define', fn() => new A);
echo A::C, "\n";

class P { const X = UNDEF_P; }
class Q extends P { const D = UNDEF_Q; }
attempt('new Q', fn() => new Q);

class R { const K = 1; const L = self::K + 1; const M = UNDEF_M; const N = UNDEF_N; }
attempt('new R', fn() => new R);

interface I { const K = UNDEF_I; }
class S implements I {}
attempt('new S', fn() => new S);

enum E { case A; }
class T { const C = [E::A => 3]; }
attempt('new T', fn() => new T);

class U { const C = [1, 2]; const D = self::C[1]; }
attempt('new U', fn() => new U);
var_dump(U::D);
--EXPECT--
A::class: ok
A::m(): ok
new A: Error: Undefined constant "UNDEF_A"
new A again: Error: Undefined constant "UNDEF_A"
A::$s: Error: Undefined constant "UNDEF_A"
new A after define: ok
5
new Q: Error: Undefined constant "UNDEF_P"
new R: Error: Undefined constant "UNDEF_M"
new S: Error: Undefined constant "UNDEF_I"
new T: TypeError: Cannot access offset of type E on array
new U: ok
int(2)
