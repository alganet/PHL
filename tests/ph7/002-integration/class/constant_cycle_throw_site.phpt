--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A self-referencing constant is raised at the reference that closes the cycle
--FILE--
<?php
class Foo {
    const A = Foo::B;
    const B = Foo::A;
    const C = [self::D, 1];
    const D = self::C;
}
enum E: int {
    case X = self::Y;
    case Y = self::X;
}
function show(Error $e) {
    echo $e->getMessage(), " @", $e->getLine(), "\n";
    foreach ($e->getTrace() as $f) echo "  ", preg_replace("/\\{closure:.*\\}/", "{closure}", $f["function"]), " @", $f["line"] ?? "-", "\n";
}
function viaFunc() { return Foo::C; }
foreach ([fn() => Foo::A, fn() => Foo::D, 'viaFunc', fn() => E::X] as $read) {
    try { $read(); } catch (Error $e) { show($e); }
}
--EXPECT--
Cannot declare self-referencing constant Foo::B @3
  [constant expression] @17
  {closure} @18
Cannot declare self-referencing constant self::C @6
  [constant expression] @17
  {closure} @18
Cannot declare self-referencing constant self::D @5
  [constant expression] @16
  viaFunc @18
Cannot declare self-referencing constant self::Y @9
  [constant expression] @17
  {closure} @18
