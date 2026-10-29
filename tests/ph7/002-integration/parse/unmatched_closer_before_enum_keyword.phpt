--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closer the scanner refused before an enum keyword is the error
--FILE--
<?php
foreach ([
    ') enum E {}',
    '] enum E : int { case A = 1; }',
    '} enum E;',
    'f( ) ) enum E {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
") enum E {}": Unmatched ')' @1
"] enum E : int { case A = 1; }": Unmatched ']' @1
"} enum E;": Unmatched '}' @1
"f( ) ) enum E {}": Unmatched ')' @1
