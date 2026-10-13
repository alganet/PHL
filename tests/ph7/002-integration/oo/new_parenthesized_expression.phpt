--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
new (expr) takes the class name the expression evaluates to: a call is called, a constant read
--FILE--
<?php
namespace N;
class A { function __construct(...$a) { echo static::class, "(", implode(",", $a), ")\n"; } }
const K = 'N\A';
function f() { return 'N\A'; }
class M { static function make() { return A::class; } function name() { return A::class; } public $c = A::class; }
$n = 'N\A'; $o = new M;
new (strtoupper('n\a'));
new (f());
new (M::make());
new ($o->name());
new ($o->c);
new (K);
new (\N\K);
new ('N\A');
new ('N\A')(1, 2);
new ($n)(3);
new (f())(4);
var_dump(new (f()) instanceof A);
$x = [new (f()), new A(6)];
echo get_class(new (A::class)), "\n";
try { new ('A'); } catch (\Error $e) { echo $e->getMessage(), "\n"; }
try { new (FOO); } catch (\Error $e) { echo $e->getMessage(), "\n"; }
class P { static function mk() { return [new (static::class), new (self::class), new (get_called_class())]; } }
class Q extends P {}
foreach (Q::mk() as $o) echo get_class($o), "\n";
echo get_class(new ($undef ?? 'N\Q')), "\n";
echo get_class(new (true ? P::class : Q::class)), "\n";
echo get_class(new (match(1) { 1 => Q::class })), "\n";
?>
--EXPECT--
N\A()
N\A()
N\A()
N\A()
N\A()
N\A()
N\A()
N\A()
N\A(1,2)
N\A(3)
N\A(4)
N\A()
bool(true)
N\A()
N\A(6)
N\A()
N\A
Class "A" not found
Undefined constant "N\FOO"
N\Q
N\P
N\Q
N\Q
N\P
N\Q
