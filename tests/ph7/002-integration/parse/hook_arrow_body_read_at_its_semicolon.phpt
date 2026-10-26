--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A hook's arrow body is read at its ; before the next hook
--FILE--
<?php
foreach ([
    'class P1 { public int $x { get => $this -> ; ; set => $value * 2 x } }',
    'class P2 { public int $x { get => $this -> x => set ; $value * 2 ; } }',
    'class P3 { public int $x { get => $this => x ; set -> $value * 2 ; } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class Q { public int $x { get => 1; set => $value * 2; } }
echo (new Q)->x, "\n";
--EXPECT--
"class P1 { public int $x { get => $this -> ; ; set => $value * 2 x } }": syntax error, unexpected token ";", expecting identifier or variable or "{" or "$" @1
"class P2 { public int $x { get => $this -> x => set ; $value * 2 ; } }": syntax error, unexpected token "=>" @1
"class P3 { public int $x { get => $this => x ; set -> $value * 2 ; } }": syntax error, unexpected token "=>" @1
1
