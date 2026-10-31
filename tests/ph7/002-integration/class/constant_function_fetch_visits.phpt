--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
constant() marks the constant it fetches, and evaluates only that enum case
--FILE--
<?php
enum Pair: int { case A = self::B; case B = self::A; }
enum Self1: int { case A = self::A; }
enum Named: int { case A = Named::A; }
enum Str: string { case A = self::B . "x"; case B = self::A . "y"; }
enum Fine: int { case A = 1; case B = self::A->value + 1; }
class K { const A = self::B; const B = self::A; }
class L { const A = self::B . 'x'; const B = self::A; }
enum Sibling: int { case A = 1; case B = "broken"; }
foreach (['Pair::A', 'Pair::B', 'Self1::A', 'Named::A', 'Str::B', 'Fine::B', 'Sibling::A', 'K::A', 'L::A'] as $c) {
    try {
        $v = constant($c);
        echo "$c = ", $v->value, "\n";
    } catch (Error $e) {
        echo "$c: ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
Pair::A: Error: Cannot declare self-referencing constant self::A
Pair::B: Error: Cannot declare self-referencing constant self::B
Self1::A: Error: Cannot declare self-referencing constant self::A
Named::A: Error: Cannot declare self-referencing constant Named::A
Str::B: Error: Cannot declare self-referencing constant self::B
Fine::B = 2
Sibling::A = 1
K::A: Error: Cannot declare self-referencing constant self::A
L::A: Error: Cannot declare self-referencing constant self::A
