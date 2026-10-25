--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A nested list with no ( after the word is refused at the token where it belongs
--FILE--
<?php
foreach ([
    'list ( $a , list , $b ) ) = $arr ;',
    'list ( $a , list fn ( , $b ) ) = $arr ;',
    'list($a, list) = $b;',
    '[$a, list] = $b;',
    '[$a, $b[list]] = [1, 2];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
list($a, list($b)) = [1, [2]];
list("list" => $c) = ["list" => 3];
echo $a, $b, $c, "\n";
--EXPECT--
"list ( $a , list , $b ) ) = $arr ;": syntax error, unexpected token ",", expecting "(" @1
"list ( $a , list fn ( , $b ) ) = $arr ;": syntax error, unexpected token "fn", expecting "(" @1
"list($a, list) = $b;": syntax error, unexpected token ")", expecting "(" @1
"[$a, list] = $b;": syntax error, unexpected token "]", expecting "(" @1
"[$a, $b[list]] = [1, 2];": syntax error, unexpected token "]", expecting "(" @1
123
