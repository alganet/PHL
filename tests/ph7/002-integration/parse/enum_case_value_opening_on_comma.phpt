--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum case value opening on a comma names the comma alone
--FILE--
<?php
foreach ([
    'enum E1 : string { case A = , "a" ; }',
    'enum E2 : string { case A = "a" ; case B = , "b" ; }',
    'enum E3 { case A = , 1; }',
    'enum E4 : string { case A = "a", B = "b"; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"enum E1 : string { case A = , \"a\" ; }": syntax error, unexpected token "," @1
"enum E2 : string { case A = \"a\" ; case B = , \"b\" ; }": syntax error, unexpected token "," @1
"enum E3 { case A = , 1; }": syntax error, unexpected token "," @1
"enum E4 : string { case A = \"a\", B = \"b\"; }": syntax error, unexpected token ",", expecting ";" @1
