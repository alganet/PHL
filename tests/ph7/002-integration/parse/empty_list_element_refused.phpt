--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty element in unset() or an anonymous class's arguments is a parse error at its comma
--FILE--
<?php
$codes = [
    'unset($a, , $b);',
    'unset($a[1],, );',
    'unset(, $a);',
    'unset();',
    'new class(1, , 2) {};',
    'new class(, 1) {};',
    'unset($a, $b,);',
    'new class(1, 2,) {};',
];
foreach ($codes as $code) {
    try {
        eval($code);
        echo $code, " compiled\n";
    } catch (ParseError $e) {
        echo $code, ' ', $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
unset($a, , $b); syntax error, unexpected token ",", expecting ")"
unset($a[1],, ); syntax error, unexpected token ",", expecting ")"
unset(, $a); syntax error, unexpected token ","
unset(); syntax error, unexpected token ")"
new class(1, , 2) {}; syntax error, unexpected token ",", expecting ")"
new class(, 1) {}; syntax error, unexpected token ","
unset($a, $b,); compiled
new class(1, 2,) {}; compiled
