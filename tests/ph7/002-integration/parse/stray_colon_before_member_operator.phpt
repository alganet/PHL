--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray `:` before a member operator with no object is named first
--FILE--
<?php
foreach ([
    'class C { const D = : :: H ; }',
    '$x = : :: H ;',
    'f( 1 : :: H );',
    '$x = [ : -> ];',
    '$x = $a ? b : :: H;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class C { const D = : :: H ; }": syntax error, unexpected token ":" @1
"$x = : :: H ;": syntax error, unexpected token ":" @1
"f( 1 : :: H );": syntax error, unexpected token ":", expecting ")" @1
"$x = [ : -> ];": syntax error, unexpected token ":", expecting "]" @1
"$x = $a ? b : :: H;": syntax error, unexpected token "::" @1
