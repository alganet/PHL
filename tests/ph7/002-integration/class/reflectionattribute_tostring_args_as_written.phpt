--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionAttribute::__toString() prints each argument as compiled, folded or as written, and evaluates none
--FILE--
<?php
namespace N;
const LOCAL = 5;
class K { const C = 1; public const D = 'x'; const A = [1, 2]; }
enum E { case One; }
#[X(PHP_EOL, \E_ALL, NO_ERROR, K::C, K::D, K::A, \N\K::C, Missing::C, K::NOPE, 1 + 2, [1, LOCAL], LOCAL, \LOCAL2, E::One, new K, null, true, 'str', 1.5, a: PHP_INT_MAX, b: K::class, c: -1, d: !true, e: [1 => 'x'])]
function foo() {}
echo (new \ReflectionFunction('N\foo'))->getAttributes()[0];
#[Y]
function bar() {}
echo (new \ReflectionFunction('N\bar'))->getAttributes()[0];
--EXPECT--
Attribute [ N\X ] {
  - Arguments [24] {
    Argument #0 [ N\PHP_EOL ]
    Argument #1 [ 30719 ]
    Argument #2 [ N\NO_ERROR ]
    Argument #3 [ 1 ]
    Argument #4 [ 'x' ]
    Argument #5 [ [1, 2] ]
    Argument #6 [ 1 ]
    Argument #7 [ \N\Missing::C ]
    Argument #8 [ \N\K::NOPE ]
    Argument #9 [ 3 ]
    Argument #10 [ [1, N\LOCAL] ]
    Argument #11 [ N\LOCAL ]
    Argument #12 [ LOCAL2 ]
    Argument #13 [ \N\E::One ]
    Argument #14 [ new \N\K() ]
    Argument #15 [ NULL ]
    Argument #16 [ true ]
    Argument #17 [ 'str' ]
    Argument #18 [ 1.5 ]
    Argument #19 [ a = N\PHP_INT_MAX ]
    Argument #20 [ b = 'N\\K' ]
    Argument #21 [ c = -1 ]
    Argument #22 [ d = false ]
    Argument #23 [ e = [1 => 'x'] ]
  }
}
Attribute [ N\Y ]
