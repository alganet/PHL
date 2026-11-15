--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class constant php substitutes at compile time is written with the compile-time precision
--DESCRIPTION--
php's compiler substitutes `K::C` when K is already in its class table --
declared earlier and bound early, an interface, a parent's constant through
a child -- and the constant is public, not deprecated and a literal; a `.`
then writes it as a string while the file compiles, so a later
ini_set('precision') does not reach it. A class still waiting for its
declaration statement (conditional, or declared later) and a deprecated
constant are converted when the code runs. Namespaced names resolve first.
--FILE--
<?php
namespace A { class K { const C = 1.23456789; } }
namespace {
class K { const C = 1.23456789; const I = 1.5 + 0.25; const M = M_PI; }
interface IF1 { const F = 3.14159265; }
class Kid extends K { }
if (true) { class Cond { const C = 5.6789123; } }
class Dep { #[\Deprecated] const X = 6.789123; }
ini_set('precision', '3');
echo 'k' . K::C, "|", 'i' . K::I, "|", 'm' . K::M, "|", 'f' . IF1::F, "|", 'kid' . Kid::C, "|", 'cond' . Cond::C, "\n";
echo 'dep' . @Dep::X, "|", K::C . 'x', "|", 'x' . \K::C, "|", 'ns' . A\K::C, "\n";
function f() { return 'f' . K::C; }
echo f(), "\n";
echo 'late' . Late::C, "\n";
class Late { const C = 7.891234; }
}
?>
--EXPECT--
k1.23456789|i1.75|m3.1415926535898|f3.14159265|kid1.23456789|cond5.68
dep6.79|1.23456789x|x1.23456789|ns1.23456789
f1.23456789
late7.89