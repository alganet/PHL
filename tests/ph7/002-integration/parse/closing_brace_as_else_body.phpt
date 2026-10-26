--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closing brace where an else or elseif body should start is named there
--FILE--
<?php
foreach ([
    'for ( ; ; ) { if ( $x ) break 1 ; else } ; continue',
    '{ if ( $x ) echo 1 ; else }',
    '{ if ($x) echo 1; elseif ($y) }',
    'function f() { if ($x) echo 1; else } echo 2;',
    'if ( $x ) echo 1 ; else }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for ( ; ; ) { if ( $x ) break 1 ; else } ; continue": syntax error, unexpected token "}" @1
"{ if ( $x ) echo 1 ; else }": syntax error, unexpected token "}" @1
"{ if ($x) echo 1; elseif ($y) }": syntax error, unexpected token "}" @1
"function f() { if ($x) echo 1; else } echo 2;": syntax error, unexpected token "}" @1
"if ( $x ) echo 1 ; else }": Unmatched '}' @1
