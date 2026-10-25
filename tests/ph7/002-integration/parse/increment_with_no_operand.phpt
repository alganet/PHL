--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A prefix `++` or `--` with no variable after it names the token past it
--FILE--
<?php
foreach ([
    'foreach ( $arr as $k => & $v ) { ++ ; }',
    '$a = ++ ;',
    'f(--);',
    '[++];',
    'return ++;',
    '5++;',
    '$a = 1; $b = $a++ + ++$a; $c = [1]; $c[0]++; echo $b, $c[0], "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $arr as $k => & $v ) { ++ ; }": syntax error, unexpected token ";" @1
"$a = ++ ;": syntax error, unexpected token ";" @1
"f(--);": syntax error, unexpected token ")" @1
"[++];": syntax error, unexpected token "]" @1
"return ++;": syntax error, unexpected token ";" @1
"5++;": syntax error, unexpected token "++" @1
42
