--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two adjacent operands inside a brace the expression left open are named before the token it stopped on
--FILE--
<?php
foreach ([
    '$o :: { $m $m new } ( ) ;',
    '$o -> { $m $m new } ;',
    '$o -> { f( $m $m new } ;',
    '$x = ${ $m $m new } ;',
    '$o -> { $m new } ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$o :: { $m $m new } ( ) ;": syntax error, unexpected variable "$m" @1
"$o -> { $m $m new } ;": syntax error, unexpected variable "$m" @1
"$o -> { f( $m $m new } ;": syntax error, unexpected variable "$m", expecting ")" @1
"$x = ${ $m $m new } ;": syntax error, unexpected variable "$m" @1
"$o -> { $m new } ;": syntax error, unexpected token "new" @1
