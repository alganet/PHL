--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray colon is named before two operands side by side after it
--FILE--
<?php
foreach ([
    'f ( : a 1 , b : 2 ) ;',
    'f ( 1 , : a 1 ) ;',
    '( : a 1 ) ;',
    '[ : a 1 ] ;',
    '$x = $a ? 1 : 2 3;',
    'f ( a : 1 2 ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"f ( : a 1 , b : 2 ) ;": syntax error, unexpected token ":" @1
"f ( 1 , : a 1 ) ;": syntax error, unexpected token ":", expecting ")" @1
"( : a 1 ) ;": syntax error, unexpected token ":" @1
"[ : a 1 ] ;": syntax error, unexpected token ":", expecting "]" @1
"$x = $a ? 1 : 2 3;": syntax error, unexpected integer "3" @1
"f ( a : 1 2 ) ;": syntax error, unexpected integer "2", expecting ")" @1
