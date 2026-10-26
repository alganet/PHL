--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A statement opening on ... is refused at the ...
--FILE--
<?php
foreach ([
    '... $a;',
    '...;',
    'function f() { ... $a; }',
    'if (1) ... $a;',
    'echo 1; ... [1];',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"... $a;": syntax error, unexpected token "...", expecting end of file @1
"...;": syntax error, unexpected token "...", expecting end of file @1
"function f() { ... $a; }": syntax error, unexpected token "..." @1
"if (1) ... $a;": syntax error, unexpected token "..." @1
"echo 1; ... [1];": syntax error, unexpected token "...", expecting end of file @1
