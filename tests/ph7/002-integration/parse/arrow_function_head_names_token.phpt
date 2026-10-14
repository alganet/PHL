--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An arrow function's head missing its "(" or "=>" names the token that stands there, not the end of the file
--FILE--
<?php
$codes = [
    'static fn;',
    'fn;',
    'static fn($x);',
    '$f = fn($x): int;',
    'f(fn($x));',
    '[fn($x)];',
    'fn($x) 1;',
    'echo (fn($x) => $x * 2)(3), "\n";',
];
foreach ($codes as $code) {
    try {
        eval($code);
    } catch (ParseError $e) {
        echo $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
syntax error, unexpected token ";", expecting "("
syntax error, unexpected token ";", expecting "("
syntax error, unexpected token ";", expecting "=>"
syntax error, unexpected token ";", expecting "=>"
syntax error, unexpected token ")", expecting "=>"
syntax error, unexpected token "]", expecting "=>"
syntax error, unexpected integer "1", expecting "=>"
6
