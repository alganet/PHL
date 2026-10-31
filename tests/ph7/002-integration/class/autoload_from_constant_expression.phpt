--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An autoloader a constant expression reaches is called from the access, with no expression frame
--FILE--
<?php
spl_autoload_register(function ($c) { throw new Exception("load $c"); });
class K { const Y = Missing::Z; }
class D {
    const A = Missing::Y;
    const B = Missing::Y + 1;
    const C = [Missing::Y];
    const E = K::Y;
    const F = UNDEF_C . "x";
}
$reads = ['A' => fn() => D::A, 'B' => fn() => D::B, 'C' => fn() => D::C, 'E' => fn() => D::E, 'F' => fn() => D::F];
foreach ($reads as $name => $read) {
    try {
        var_dump($read());
    } catch (Throwable $e) {
        echo "$name: ", $e->getMessage(), " @", $e->getLine(), "\n";
        foreach ($e->getTrace() as $f) {
            echo "  ", preg_replace('/\{closure:.*\}/', '{closure}', $f["function"]), " @", $f["line"] ?? "-", "\n";
        }
    }
}
--EXPECT--
A: load Missing @2
  {closure} @11
  {closure} @14
B: load Missing @2
  {closure} @11
  {closure} @14
C: load Missing @2
  {closure} @11
  {closure} @14
E: load Missing @2
  {closure} @11
  {closure} @14
F: Undefined constant "UNDEF_C" @9
  [constant expression] @11
  {closure} @14
