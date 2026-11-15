--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class constant whose initializer php reduces at compile time is substituted too
--DESCRIPTION--
php's compiler reduces a constant's initializer while it compiles the
declaration: `self::C` (or the class's own name) for a constant declared
EARLIER in that class, `K::C` of another class it already knows, a chain of
such constants -- and the result is a literal it substitutes into a `.`,
written with the compile-time precision. A constant declared LATER, one
inherited from the parent (`self::B`, `parent::B` in a child), and the
constants of a class php does not bind while compiling (an enum, a class
using a trait) stay to the run time.
--FILE--
<?php
class K { const C = 1.23456789; const D = self::C * 2; const E = self::F + 1; const F = 2.3456789; const G = K::C / 3; const H = self::D + 0.1; }
class O { const X = K::C * 10; }
class P2 { const B = 1.11111111; }
class Ch extends P2 { const Y = self::B * 3; const Z = parent::B * 3; const A = 1.23456789; const W = self::A * 2; }
interface I2 { const A = 1.23456789; const E = self::A * 2; }
enum En { const A = 1.23456789; const E = self::A * 2; case X; }
trait Tr { public $p; }
class WithT { use Tr; const A = 1.23456789; const E = self::A * 2; }
ini_set('precision', '3');
echo 'd' . K::D, '|e' . K::E, '|g' . K::G, '|h' . K::H, '|x' . O::X, "\n";
echo 'y' . Ch::Y, '|z' . Ch::Z, '|w' . Ch::W, '|i' . I2::E, '|en' . En::E, '|wt' . WithT::E, "\n";
?>
--EXPECT--
d2.46913578|e3.35|g0.41152263|h2.56913578|x12.3456789
y3.33|z3.33|w2.46913578|i2.46913578|en2.47|wt2.47