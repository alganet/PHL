--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `(` after a number is php's parse error at the `(`, ahead of a bracket left open
--FILE--
<?php
foreach ([
    '$x = 2 (;',
    '[ 1 , [ 2 ( , 3 ] ] ;',
    '[2 (];',
    '2 (3);',
    'echo 1.5(2);',
    'echo array(1 (;',
    '$f = "strlen"; echo $f("ab"), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = 2 (;": syntax error, unexpected token "(" @1
"[ 1 , [ 2 ( , 3 ] ] ;": syntax error, unexpected token "(", expecting "]" @1
"[2 (];": syntax error, unexpected token "(", expecting "]" @1
"2 (3);": syntax error, unexpected token "(" @1
"echo 1.5(2);": syntax error, unexpected token "(", expecting "," or ";" @1
"echo array(1 (;": syntax error, unexpected token "(", expecting ")" @1
2
