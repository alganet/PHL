--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A prefix-only operator after an operand is named before what follows it
--FILE--
<?php
foreach ([
    '$o ! && $p;',
    '$o instanceof Foo ! && $p instanceof Bar ;',
    '$o ~ && $p;',
    '$o @ && $p;',
    '$o (int) && $p;',
    'echo $o ! && $p;',
    'f( $o ! && 1 );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$b = 0; $c = 1;
var_dump(!$b && ~$c, 1 + -2 - (int)"3");
--EXPECT--
"$o ! && $p;": syntax error, unexpected token "!" @1
"$o instanceof Foo ! && $p instanceof Bar ;": syntax error, unexpected token "!" @1
"$o ~ && $p;": syntax error, unexpected token "~" @1
"$o @ && $p;": syntax error, unexpected token "@" @1
"$o (int) && $p;": syntax error, unexpected token "(int)" @1
"echo $o ! && $p;": syntax error, unexpected token "!", expecting "," or ";" @1
"f( $o ! && 1 );": syntax error, unexpected token "!", expecting ")" @1
bool(true)
int(-4)
