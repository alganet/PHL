--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Intersections that only overlap, or that a class subsumes only by inheritance, stand
--FILE--
<?php
namespace N;
interface A {} interface B {} interface C {}
class K implements A, B, C {}
function f((A&B)|(A&C) $x) { return 1; }
function g(C|(A&B)|int $x) { return 2; }
function h((A&\Iterator)|\Traversable $x): (A&B)|null { return null; }
echo f(new K), g(new K), var_export(h(new \ArrayIterator([])), true), "\n";
echo (new \ReflectionFunction('N\g'))->getParameters()[0]->getType(), "\n";
?>
--EXPECT--
12NULL
N\C|(N\A&N\B)|int
