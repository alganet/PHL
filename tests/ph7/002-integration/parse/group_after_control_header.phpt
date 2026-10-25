--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A group opening the statement after a control header is no call: a reserved word in it is named itself
--FILE--
<?php
foreach ([
    'if (1) ( continue ;',
    'while (0) ( echo ;',
    'foreach ([] as $v) ( break ;',
    'for (;;) ( if ;',
    'f( continue ;',
    'if (1) (fn () => print "ran\n")();',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"if (1) ( continue ;": syntax error, unexpected token "continue" @1
"while (0) ( echo ;": syntax error, unexpected token "echo" @1
"foreach ([] as $v) ( break ;": syntax error, unexpected token "break" @1
"for (;;) ( if ;": syntax error, unexpected token "if" @1
"f( continue ;": syntax error, unexpected token ";", expecting ":" @1
ran
