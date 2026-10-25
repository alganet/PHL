--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An entry whose => has no value after it names the next entry's comma or the closer
--FILE--
<?php
foreach ([
    '$a = ["k" => , 4];',
    '$a = array("k" => , 4);',
    '[1, "k" => , 2];',
    '$a = ["k" => ];',
    'list("k" => , $b) = $x;',
    '["k" => , $b] = $x;',
    'list("k" => ) = $x;',
    'list("a" => $a, "b" => $b) = ["a" => 1, "b" => 2]; echo $a, $b, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a = [\"k\" => , 4];": syntax error, unexpected token "," @1
"$a = array(\"k\" => , 4);": syntax error, unexpected token "," @1
"[1, \"k\" => , 2];": syntax error, unexpected token "," @1
"$a = [\"k\" => ];": syntax error, unexpected token "]" @1
"list(\"k\" => , $b) = $x;": syntax error, unexpected token "," @1
"[\"k\" => , $b] = $x;": syntax error, unexpected token "," @1
"list(\"k\" => ) = $x;": syntax error, unexpected token ")" @1
12
