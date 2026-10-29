--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A spread element takes no key: its `=>` is php's parse error, wanting the literal's closer
--FILE--
<?php
foreach ([
    '$a = [ 1 , ... "k" => 2 ];',
    '$a = array( ... $b => 2 );',
    '$a = [ ... => 2 ];',
    '$a = [ ... $b $c => 2 ];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$b = ["x" => 1];
$a = [...$b, "y" => 2];
echo json_encode($a), "\n";
--EXPECT--
"$a = [ 1 , ... \"k\" => 2 ];": syntax error, unexpected token "=>", expecting "]" @1
"$a = array( ... $b => 2 );": syntax error, unexpected token "=>", expecting ")" @1
"$a = [ ... => 2 ];": syntax error, unexpected token "=>" @1
"$a = [ ... $b $c => 2 ];": syntax error, unexpected variable "$c", expecting "]" @1
{"x":1,"y":2}
