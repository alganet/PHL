--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A member name's empty braces are named before an operand after them
--FILE--
<?php
foreach ([
    '$o :: { } $m ( ) ;',
    '$o -> { } $m ;',
    '$x = $o?->{ } $m;',
    'f( $o -> { } $m );',
    '$o -> {"a"} $m ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$o :: { } $m ( ) ;": syntax error, unexpected token "}" @1
"$o -> { } $m ;": syntax error, unexpected token "}" @1
"$x = $o?->{ } $m;": syntax error, unexpected token "}" @1
"f( $o -> { } $m );": syntax error, unexpected token "}" @1
"$o -> {\"a\"} $m ;": syntax error, unexpected variable "$m" @1
