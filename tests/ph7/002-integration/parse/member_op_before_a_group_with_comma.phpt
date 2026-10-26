--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ( after a member operator is named before a comma inside it
--FILE--
<?php
foreach ([
    '$x = $d :: ( E , 1 ) ;',
    '$x = $d -> ( E , 1 ) ;',
    '$x = $d ?-> ( E , 1 ) ;',
    '$x = A :: ( 1 , 2 );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = $d :: ( E , 1 ) ;": syntax error, unexpected token "(" @1
"$x = $d -> ( E , 1 ) ;": syntax error, unexpected token "(", expecting identifier or variable or "{" or "$" @1
"$x = $d ?-> ( E , 1 ) ;": syntax error, unexpected token "(", expecting identifier or variable or "{" or "$" @1
"$x = A :: ( 1 , 2 );": syntax error, unexpected token "(" @1
