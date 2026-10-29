--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A word opening no variable right after =& is named before what it would read
--FILE--
<?php
foreach ([
    '$s = & function #[A] -> p ;',
    '$s = & function f ;',
    '$s = & fn ;',
    '$s = & static function ;',
    '$s = & match ;',
    '$s =& print 1;',
    '$s = & static ;',
    '$s = & new A ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$s = & function #[A] -> p ;": syntax error, unexpected token "function" @1
"$s = & function f ;": syntax error, unexpected token "function" @1
"$s = & fn ;": syntax error, unexpected token "fn" @1
"$s = & static function ;": syntax error, unexpected token "function", expecting "::" @1
"$s = & match ;": syntax error, unexpected token "match" @1
"$s =& print 1;": syntax error, unexpected token "print" @1
"$s = & static ;": syntax error, unexpected token ";", expecting "::" @1
"$s = & new A ;": syntax error, unexpected token ";", expecting "(" @1
