--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty call argument is refused at its comma before the argument after it is read
--FILE--
<?php
foreach ([
    'f ( , list ) ;',
    'f ( 1 , , list ) ;',
    'f ( , list ( ) ) ;',
    '$o->m ( , isset ) ;',
    'f ( , 1 ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
list ( , $b ) = [1, 2];
echo $b, "\n";
--EXPECT--
"f ( , list ) ;": syntax error, unexpected token "," @1
"f ( 1 , , list ) ;": syntax error, unexpected token ",", expecting ")" @1
"f ( , list ( ) ) ;": syntax error, unexpected token "," @1
"$o->m ( , isset ) ;": syntax error, unexpected token "," @1
"f ( , 1 ) ;": syntax error, unexpected token "," @1
2
