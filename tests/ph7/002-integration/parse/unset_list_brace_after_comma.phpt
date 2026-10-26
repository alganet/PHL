--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A brace after a comma in unset() wants the list's )
--FILE--
<?php
foreach ([
    'unset ( $a , { $b [ 1 ] ) ;',
    'unset ( { $b ) ;',
    'unset ( $a { ) ;',
    'isset ( $a , { $b ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$a = [1, 2];
unset($a[0], $b);
echo count($a), "\n";
--EXPECT--
"unset ( $a , { $b [ 1 ] ) ;": syntax error, unexpected token "{", expecting ")" @1
"unset ( { $b ) ;": syntax error, unexpected token "{" @1
"unset ( $a { ) ;": syntax error, unexpected token "{", expecting "->" or "?->" or "[" @1
"isset ( $a , { $b ) ;": syntax error, unexpected token "{", expecting ")" @1
1
