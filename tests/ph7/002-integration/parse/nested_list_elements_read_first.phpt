--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A nested list()'s own elements are read before the outer list is found to lack its =
--FILE--
<?php
foreach ([
    'list ( $a , list ( , $b = ) ) $arr ;',
    'list ( $a , list ( , $b $c ) ) $arr ;',
    'list ( list ( list ( $b = ) ) ) $x ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
list ( $a , list ( , $b ) ) = [1, [2, 3]];
echo $a, $b, "\n";
--EXPECT--
"list ( $a , list ( , $b = ) ) $arr ;": syntax error, unexpected token ")" @1
"list ( $a , list ( , $b $c ) ) $arr ;": syntax error, unexpected variable "$c", expecting ")" @1
"list ( list ( list ( $b = ) ) ) $x ;": syntax error, unexpected token ")" @1
13
