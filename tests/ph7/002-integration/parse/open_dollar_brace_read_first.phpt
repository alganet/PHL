--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
What a ${ left open holds is read before the ; that cuts it is named
--FILE--
<?php
foreach ([
    '${x = 1 ;',
    '$v = ${ 1 2 ;',
    '$v = ${ $a = ;',
    '$v = ${ 1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"${x = 1 ;": syntax error, unexpected token "=" @1
"$v = ${ 1 2 ;": syntax error, unexpected integer "2" @1
"$v = ${ $a = ;": syntax error, unexpected token ";" @1
"$v = ${ 1 ;": syntax error, unexpected token ";" @1
