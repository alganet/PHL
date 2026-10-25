--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum case's value is followed by its `;` and nothing else
--FILE--
<?php
foreach ([
    'enum E1 : int { case B = 1 }',
    'enum E2 : int { case B = 1, C = 2; }',
    'enum E3 : int { case B = 1 2; }',
    'enum E4 : int { case B = 1; case C = 2 }',
    'enum E5 { case B = 1 }',
    'enum E6 { case B = 1, C; }',
    'enum E7 : string { case A = "a"; case B = "b" . "c"; } echo E7::B->value, count(E7::cases()), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"enum E1 : int { case B = 1 }": syntax error, unexpected token "}", expecting ";" @1
"enum E2 : int { case B = 1, C = 2; }": syntax error, unexpected token ",", expecting ";" @1
"enum E3 : int { case B = 1 2; }": syntax error, unexpected integer "2", expecting ";" @1
"enum E4 : int { case B = 1; case C = 2 }": syntax error, unexpected token "}", expecting ";" @1
"enum E5 { case B = 1 }": syntax error, unexpected token "}", expecting ";" @1
"enum E6 { case B = 1, C; }": syntax error, unexpected token ",", expecting ";" @1
bc2
