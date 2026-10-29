--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A member operator after a bare number is refused itself, before the name it is missing
--FILE--
<?php
foreach ([
    '$x = 2 -> 1;',
    '$x = 2 ?-> ;',
    '$x = 1.5 :: ;',
    'f(2 -> );',
    '$x = [2 -> ];',
    'class P { public int $x { set => $value * 2 -> } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo @(2)->b ?? "null", "\n";
--EXPECT--
"$x = 2 -> 1;": syntax error, unexpected token "->" @1
"$x = 2 ?-> ;": syntax error, unexpected token "?->" @1
"$x = 1.5 :: ;": syntax error, unexpected token "::" @1
"f(2 -> );": syntax error, unexpected token "->", expecting ")" @1
"$x = [2 -> ];": syntax error, unexpected token "->", expecting "]" @1
"class P { public int $x { set => $value * 2 -> } }": syntax error, unexpected token "->" @1
null
