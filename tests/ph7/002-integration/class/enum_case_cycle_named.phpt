--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A cycle between enum cases names the reference that closed it, as written
--FILE--
<?php
enum Pair: int { case A = self::B; case B = self::A; }
enum Self1: int { case A = self::A; }
enum Named: int { case A = Named::A; }
enum Str: string { case A = self::B . "x"; case B = self::A . "y"; }
enum Fine: int { case A = 1; case B = self::A->value + 1; }
$reads = [
    'Pair::A' => fn() => Pair::A, 'Pair::B' => fn() => Pair::B, 'Self1::A' => fn() => Self1::A,
    'Named::A' => fn() => Named::A, 'Str::B' => fn() => Str::B, 'Fine::B' => fn() => Fine::B,
];
foreach ($reads as $c => $read) {
    try {
        $v = $read();
        echo "$c = ", $v->value, "\n";
    } catch (Error $e) {
        echo "$c: ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
Pair::A: Error: Cannot declare self-referencing constant self::B
Pair::B: Error: Cannot declare self-referencing constant self::B
Self1::A: Error: Cannot declare self-referencing constant self::A
Named::A: Error: Cannot declare self-referencing constant Named::A
Str::B: Error: Cannot declare self-referencing constant self::B
Fine::B = 2
