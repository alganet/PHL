--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `...` after an operand spreads nothing: php's parse error at it
--FILE--
<?php
foreach ([
    '$g = $obj -> method ... ) ;',
    '$a ...;',
    'return $a ...;',
    'echo 1 ...;',
    'f(1 ...);',
    'function h(...$a) { return count($a); } echo h(...[1, 2]), "\n";',
    '$f = strlen(...); echo $f("ab"), [...[1, 2], 3][2], "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$g = $obj -> method ... ) ;": syntax error, unexpected token "..." @1
"$a ...;": syntax error, unexpected token "..." @1
"return $a ...;": syntax error, unexpected token "...", expecting ";" @1
"echo 1 ...;": syntax error, unexpected token "...", expecting "," or ";" @1
"f(1 ...);": syntax error, unexpected token "...", expecting ")" @1
2
23
