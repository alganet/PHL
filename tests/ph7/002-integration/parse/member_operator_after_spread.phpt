--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A member operator right after `...` opens no operand and is php's error at it
--FILE--
<?php
foreach ([
    'printf ( "%d" , ... :: 1 ] ) ;',
    'f( ... -> x ) ;',
    '$a = [ ... :: 1 ];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"printf ( \"%d\" , ... :: 1 ] ) ;": syntax error, unexpected token "::" @1
"f( ... -> x ) ;": syntax error, unexpected token "->" @1
"$a = [ ... :: 1 ];": syntax error, unexpected token "::" @1
