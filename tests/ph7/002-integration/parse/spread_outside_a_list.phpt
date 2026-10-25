--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A spread outside a call's arguments or an array literal's entries is refused
--FILE--
<?php
foreach ([
    'echo ...$a;',
    '$x = ...$a;',
    'return ...$a;',
    'echo (...$a);',
    '$x = 1 + ...$a;',
    'isset(...$a);',
    '$a[...$b];',
    'class C { static function and(...$a) { return count($a); } } $c = "strlen"; echo C::and(...[1, 2]), "strlen"(...["ab"]), $c(...["abc"]), count([...[1], ...[2]]), count(array(...[3])), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"echo ...$a;": syntax error, unexpected token "..." @1
"$x = ...$a;": syntax error, unexpected token "..." @1
"return ...$a;": syntax error, unexpected token "...", expecting ";" @1
"echo (...$a);": syntax error, unexpected token "..." @1
"$x = 1 + ...$a;": syntax error, unexpected token "..." @1
"isset(...$a);": syntax error, unexpected token "..." @1
"$a[...$b];": syntax error, unexpected token "...", expecting "]" @1
22321
