--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionClass's export names a trait as one and omits an empty enum-cases block
--FILE--
<?php
trait T { public $p = 1; function m() {} }
enum E {}
enum F { case A; }
foreach ([T::class, E::class, F::class] as $c) {
    $lines = explode("\n", (string)new ReflectionClass($c));
    echo preg_replace('/@@ .*/', '@@', implode("\n", array_slice($lines, 0, 8))), "\n==\n";
}

--EXPECT--
Trait [ <user> trait T ] {
  @@

  - Constants [0] {
  }

  - Static properties [0] {
  }
==
Enum [ <user> enum E implements UnitEnum ] {
  @@

  - Constants [0] {
  }

  - Static properties [0] {
  }
==
Enum [ <user> enum F implements UnitEnum ] {
  @@

  - Enum cases [1] {
    Case A
  }

  - Constants [0] {
==
