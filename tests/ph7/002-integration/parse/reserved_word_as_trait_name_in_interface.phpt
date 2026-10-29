--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word where an interface's trait use names a trait is named
--FILE--
<?php
foreach ([
    'interface I { use const C = 1 ; }',
    'interface I { use function f ; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"interface I { use const C = 1 ; }": syntax error, unexpected token "const" @1
"interface I { use function f ; }": syntax error, unexpected token "function" @1
