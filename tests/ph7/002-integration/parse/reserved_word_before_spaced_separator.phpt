--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word before a spaced separator is no qualified name
--FILE--
<?php
foreach ([
    '( catch \A $e );',
    '$x = ( catch \A );',
    'try { } ( catch \A\B $e ) { }',
    '$x = [ default \A ];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo list\Item::class, " ", default\A::class, " ", namespace\strlen("ab"), "\n";
--EXPECT--
"( catch \\A $e );": syntax error, unexpected token "catch" @1
"$x = ( catch \\A );": syntax error, unexpected token "catch" @1
"try { } ( catch \\A\\B $e ) { }": syntax error, unexpected token "catch" @1
"$x = [ default \\A ];": syntax error, unexpected token "default", expecting "]" @1
list\Item default\A 2
