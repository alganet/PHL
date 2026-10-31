--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constant expression that meets a self-referencing constant says nothing more
--FILE--
<?php
enum E: int { case A = self::B->value; case B = self::C->value; case C = self::A->value; }
class K { const A = self::B->x; const B = self::A; }
class L { const A = self::B[0] . self::B; const B = self::A; }
$reads = ['E::B' => fn() => E::B, 'K::A' => fn() => K::A, 'L::A' => fn() => L::A];
foreach ($reads as $c => $read) {
    try {
        var_dump($read());
    } catch (Error $e) {
        echo "$c: ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
E::B: Error: Cannot declare self-referencing constant self::B
K::A: Error: Cannot declare self-referencing constant self::B
L::A: Error: Cannot declare self-referencing constant self::B
