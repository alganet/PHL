--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty argument before a ... is named at its comma
--FILE--
<?php
foreach ([
    '$f = strlen ( , ... ) ;',
    'f( 1, , ... );',
    'f( , ...$a );',
    'f( 1, , ...$a );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
function g(...$a) { return count($a); }
echo strlen(...)("ab"), g(...[1, 2, 3]), "\n";
--EXPECT--
"$f = strlen ( , ... ) ;": syntax error, unexpected token "," @1
"f( 1, , ... );": syntax error, unexpected token ",", expecting ")" @1
"f( , ...$a );": syntax error, unexpected token "," @1
"f( 1, , ...$a );": syntax error, unexpected token ",", expecting ")" @1
23
