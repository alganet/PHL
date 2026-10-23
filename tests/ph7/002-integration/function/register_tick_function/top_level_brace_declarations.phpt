--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class, function, interface, trait or enum declared inside a plain top-level { } block does not tick, as one outside it does not; one inside an if body does
--FILE--
<?php
declare(ticks=1);
register_tick_function(function () { echo "  t\n"; });
echo "a\n";
{ class A {} }
echo "b\n";
{ function f() {} }
echo "c\n";
{ { class B {} } }
echo "d\n";
if (1) { class C {} }
echo "e\n";
{ interface I {} trait T {} enum E {} }
echo "f\n";
{ echo "x\n"; class D {} echo "y\n"; }
echo "g\n";
class Z {}
echo "h\n";
--EXPECT--
  t
a
  t
b
  t
c
  t
d
  t
  t
e
  t
f
  t
x
  t
y
  t
g
  t
h
  t
