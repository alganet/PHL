--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum backing type's `(` group nothing closes is read as php reads a type, not refused at its bracket
--FILE--
<?php
foreach ([
    'enum E1 : ( implements I {}',
    'enum E2 : ( {}',
    'enum E3 : ( int {}',
    'enum E4 : (A&B {}',
    'enum E5 : (A& {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
enum S : string { case A = 'a'; }
echo S::A->value, "\n";
--EXPECT--
"enum E1 : ( implements I {}": syntax error, unexpected token "implements" @1
"enum E2 : ( {}": syntax error, unexpected token "{" @1
"enum E3 : ( int {}": syntax error, unexpected token "{", expecting token "&" @1
"enum E4 : (A&B {}": syntax error, unexpected token "{", expecting token "&" or ")" @1
"enum E5 : (A& {}": syntax error, unexpected token "{" @1
a
