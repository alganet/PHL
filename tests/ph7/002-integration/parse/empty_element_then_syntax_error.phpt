--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A syntax error in an array literal beats its empty element's fatal
--FILE--
<?php
foreach ([
    '$x = [ , 1 2 ];',
    'static $a = [ , 1 2 ] , $b ;',
    '$x = array( 1, , 2 3 );',
    '$x = [ , 1 => 2 3 ];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
[ , $b ] = [1, 2];
echo $b, "\n";
--EXPECT--
"$x = [ , 1 2 ];": syntax error, unexpected integer "2", expecting "]" @1
"static $a = [ , 1 2 ] , $b ;": syntax error, unexpected integer "2", expecting "]" @1
"$x = array( 1, , 2 3 );": syntax error, unexpected integer "3", expecting ")" @1
"$x = [ , 1 => 2 3 ];": syntax error, unexpected integer "3", expecting "]" @1
2
