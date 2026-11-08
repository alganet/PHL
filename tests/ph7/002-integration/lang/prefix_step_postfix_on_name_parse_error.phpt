--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A postfix step on a name a prefix step opened is refused wanting the name to go on
--FILE--
<?php
foreach ([
    '--A-- <?php',
    '--A-- < ? 1 : 2;',
    '++A-- <?',
    '--A::B-- <?',
    '--A::B-- < 1;',
    '--[1] -- <?',
    '--A-- . "x";',
    'A::B-- <?',
    '-A::B-- <?',
    '--$x::B-- <?',
] as $code) {
    try {
        eval($code);
    } catch (ParseError $e) {
        echo $code, ' => ', $e->getMessage(), "\n";
    }
}
--EXPECT--
--A-- <?php => syntax error, unexpected token "--", expecting "->" or "?->" or "["
--A-- < ? 1 : 2; => syntax error, unexpected token "--", expecting "->" or "?->" or "["
++A-- <? => syntax error, unexpected token "--", expecting "->" or "?->" or "["
--A::B-- <? => syntax error, unexpected token "--", expecting "->" or "?->" or "["
--A::B-- < 1; => syntax error, unexpected token "--", expecting "->" or "?->" or "["
--[1] -- <? => syntax error, unexpected token "--", expecting "->" or "?->" or "["
--A-- . "x"; => syntax error, unexpected token "--", expecting "->" or "?->" or "["
A::B-- <? => syntax error, unexpected token "--"
-A::B-- <? => syntax error, unexpected token "--"
--$x::B-- <? => syntax error, unexpected token "--", expecting "->" or "?->" or "["
