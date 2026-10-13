--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
isset() of a subscript or property read off a temporary answers without a warning
--FILE--
<?php
class A {
    public static $b = ['x' => 1];
    public $p = 2;
    const B = [1];
    function f() { return isset(static::$b, self::$b['x'], $this?->p); }
}
function f() { return new A; }
$a = ['x' => new A]; $s = "abc"; $o = new A;
var_dump(isset("abc"[0]), isset("abc"[5]), isset($s[1]), isset($a['x']->p), isset(A::$b['x']));
var_dump(isset(f()->p), isset(f()::$b), isset($o?->p), isset($o->q), isset(f()->p['z']));
var_dump(isset(PHP_EOL[0]), isset(A::B[0]), isset(A::B[3]), isset([1, 2][1]), $o->f());
?>
--EXPECT--
bool(true)
bool(false)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(false)
bool(false)
bool(true)
bool(true)
bool(false)
bool(true)
bool(true)
