--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An operator owed its operand before a closer is named first, in an expression its brackets leave open
--FILE--
<?php
foreach ([
    '$x = ( bool ( $c . ) array ) $e ;',
    '$x = ( f ( $c . ) array ) ;',
    '$x = ( ( ! ) array ) ;',
    '$x = ( ( $c ++ ) array ) ;',
    '$x = ( f ( $c , ) array ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = ( bool ( $c . ) array ) $e ;": syntax error, unexpected token ")" @1
"$x = ( f ( $c . ) array ) ;": syntax error, unexpected token ")" @1
"$x = ( ( ! ) array ) ;": syntax error, unexpected token ")" @1
"$x = ( ( $c ++ ) array ) ;": syntax error, unexpected token "array" @1
"$x = ( f ( $c , ) array ) ;": syntax error, unexpected token "array" @1
