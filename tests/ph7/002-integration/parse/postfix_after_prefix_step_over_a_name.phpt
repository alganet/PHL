--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A postfix ++ or -- after a prefix one over a name wants that name to go on as a variable
--FILE--
<?php
/* php reads a prefix step wanting a variable; a name, a class constant, a
 * magic constant or a short array can still become one, so the postfix step
 * after it is named with "->", "?->" or "[" -- whatever the enclosing
 * construct would close with. So is one after a string or a parenthesized
 * operand; a number is refused at the number itself. */
foreach ([
    '-- A -- ;',
    '++ A\B -- ;',
    '-- A ++ ;',
    '-- A::B -- ;',
    '-- A::class ++ ;',
    '-- __LINE__ -- ;',
    '-- [1] -- ;',
    'echo -- A --;',
    'f( -- A -- );',
    '$a = [ -- A -- ];',
    '-- A -- + 1;',
    '-- "x" -- ;',
    '-- 1 -- ;',
    '-- ( A ) -- ;',
    'A -- ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
"-- A -- ;": syntax error, unexpected token "--", expecting "->" or "?->" or "["
"++ A\\B -- ;": syntax error, unexpected token "--", expecting "->" or "?->" or "["
"-- A ++ ;": syntax error, unexpected token "++", expecting "->" or "?->" or "["
"-- A::B -- ;": syntax error, unexpected token "--", expecting "->" or "?->" or "["
"-- A::class ++ ;": syntax error, unexpected token "++", expecting "->" or "?->" or "["
"-- __LINE__ -- ;": syntax error, unexpected token "--", expecting "->" or "?->" or "["
"-- [1] -- ;": syntax error, unexpected token "--", expecting "->" or "?->" or "["
"echo -- A --;": syntax error, unexpected token "--", expecting "->" or "?->" or "["
"f( -- A -- );": syntax error, unexpected token "--", expecting "->" or "?->" or "["
"$a = [ -- A -- ];": syntax error, unexpected token "--", expecting "->" or "?->" or "["
"-- A -- + 1;": syntax error, unexpected token "--", expecting "->" or "?->" or "["
"-- \"x\" -- ;": syntax error, unexpected token "--", expecting "->" or "?->" or "["
"-- 1 -- ;": syntax error, unexpected integer "1"
"-- ( A ) -- ;": syntax error, unexpected token "--", expecting "->" or "?->" or "["
"A -- ;": syntax error, unexpected token "--"
