--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A group written to with no value after the operator is named at the operator
--FILE--
<?php
foreach ([
    '$y = $a ? $b : ( $c ? : $d ?? $e ) = ;',
    '( $a ?: $b ) .= ;',
    'f( ( $c ?: $d ) = );',
    '[ ( $c ?: $d ) = ];',
    'f( match(1) { 1 => 2 } = );',
    'echo 1 = ;',
    '$a + $b = ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$y = $a ? $b : ( $c ? : $d ?? $e ) = ;": syntax error, unexpected token "=" @1
"( $a ?: $b ) .= ;": syntax error, unexpected token ".=" @1
"f( ( $c ?: $d ) = );": syntax error, unexpected token "=", expecting ")" @1
"[ ( $c ?: $d ) = ];": syntax error, unexpected token "=", expecting "]" @1
"f( match(1) { 1 => 2 } = );": syntax error, unexpected token "=", expecting ")" @1
"echo 1 = ;": syntax error, unexpected token "=", expecting "," or ";" @1
"$a + $b = ;": syntax error, unexpected token ";" @1
