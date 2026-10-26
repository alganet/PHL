--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray colon before an ellipsis is named itself; a label's colon leaves the ellipsis named
--FILE--
<?php
foreach ([
    'f ( a : 1 , b : 2 : ... $rest ) ;',
    'f ( 2 : ... $r ) ;',
    '[ 1 : ... $r ];',
    'echo 1 : ... $r;',
    'f ( a : ... $r ) ;',
    'f ( $a ? 1 : ... $r ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"f ( a : 1 , b : 2 : ... $rest ) ;": syntax error, unexpected token ":", expecting ")" @1
"f ( 2 : ... $r ) ;": syntax error, unexpected token ":", expecting ")" @1
"[ 1 : ... $r ];": syntax error, unexpected token ":", expecting "]" @1
"echo 1 : ... $r;": syntax error, unexpected token ":", expecting "," or ";" @1
"f ( a : ... $r ) ;": syntax error, unexpected token "..." @1
"f ( $a ? 1 : ... $r ) ;": syntax error, unexpected token "..." @1
