--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma inside a braced member name is named where it stands
--FILE--
<?php
foreach ([
    'echo $a -> { b , 1 } ;',
    'echo $a ?-> { b ?-> c ( ) , $d ;',
    '$x = $a -> { , } ;',
    '$x = $a -> { b , } ;',
    '$x = A :: { b , 1 } ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$o = new stdClass;
$o->{"a" . "b"} = 1;
echo $o->{"ab"}, "\n";
--EXPECT--
"echo $a -> { b , 1 } ;": syntax error, unexpected token "," @1
"echo $a ?-> { b ?-> c ( ) , $d ;": syntax error, unexpected token "," @1
"$x = $a -> { , } ;": syntax error, unexpected token "," @1
"$x = $a -> { b , } ;": syntax error, unexpected token "," @1
"$x = A :: { b , 1 } ;": syntax error, unexpected token "," @1
1
