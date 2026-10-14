--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Whatever follows a match subject other than its arm list is a parse error expecting "{"
--FILE--
<?php
$codes = [
    'match(1);',
    'match(1) 2;',
    '$x = match(1) + 2;',
    'f(match(1));',
    'match(1)->x;',
    'match(1) [];',
    'match() {};',
    'echo match(1) { 1 => "ok" }, "\n";',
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
syntax error, unexpected token ";", expecting "{"
syntax error, unexpected integer "2", expecting "{"
syntax error, unexpected token "+", expecting "{"
syntax error, unexpected token ")", expecting "{"
syntax error, unexpected token "->", expecting "{"
syntax error, unexpected token "[", expecting "{"
syntax error, unexpected token ")"
ok
