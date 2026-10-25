--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unset() element after a comma that no variable starts with wants the list's )
--FILE--
<?php
foreach ([
    'unset($a, { });',
    'unset($a, 1);',
    'unset($a, => 1);',
    'unset($a, -1);',
    'unset({ });',
    'unset($a, "x");',
    '$a = 1; $b = [1]; unset($a, $b[0],); var_dump(isset($a), $b);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"unset($a, { });": syntax error, unexpected token "{", expecting ")" @1
"unset($a, 1);": syntax error, unexpected integer "1", expecting ")" @1
"unset($a, => 1);": syntax error, unexpected token "=>", expecting ")" @1
"unset($a, -1);": syntax error, unexpected token "-", expecting ")" @1
"unset({ });": syntax error, unexpected token "{" @1
"unset($a, \"x\");": syntax error, unexpected token ")", expecting "->" or "?->" or "[" @1
bool(false)
array(0) {
}
