--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A group before a stray colon is read first, and its own error is the answer
--FILE--
<?php
foreach ([
    '$a = ( -- ) : 1;',
    '$a = ( 1 + ) : 1;',
    '$a = ( 1 2 ) : 3;',
    '$a = (1) + ( - ) : 2;',
    '$a = ( 1 ) : 1;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a = ( -- ) : 1;": syntax error, unexpected token ")" @1
"$a = ( 1 + ) : 1;": syntax error, unexpected token ")" @1
"$a = ( 1 2 ) : 3;": syntax error, unexpected integer "2" @1
"$a = (1) + ( - ) : 2;": syntax error, unexpected token ")" @1
"$a = ( 1 ) : 1;": syntax error, unexpected token ":" @1
