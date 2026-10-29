--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A step right after a postfix step is named before the token after it
--FILE--
<?php
foreach ([
    '$i ++ ++ :: ;',
    '$i ++ ++ ) ;',
    '$a [ 0 ] ++ ++ -> ;',
    'f() -- -- #[A] ;',
    'f( $i ++ ++ :: );',
    '$a = [ $i ++ ++ :: ];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$i ++ ++ :: ;": syntax error, unexpected token "++" @1
"$i ++ ++ ) ;": syntax error, unexpected token "++" @1
"$a [ 0 ] ++ ++ -> ;": syntax error, unexpected token "++" @1
"f() -- -- #[A] ;": syntax error, unexpected token "--" @1
"f( $i ++ ++ :: );": syntax error, unexpected token "++", expecting ")" @1
"$a = [ $i ++ ++ :: ];": syntax error, unexpected token "++", expecting "]" @1
