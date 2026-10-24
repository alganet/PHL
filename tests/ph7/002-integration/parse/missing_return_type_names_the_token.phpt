--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A return type missing after the colon is php's plain syntax error at the token that stands there
--FILE--
<?php
foreach ([
    'function rtf1(): ; {}',
    'function rtf2(): {}',
    'function rtf3(): ?{}',
    'function rtf4(): : int {}',
    'function rtf5(): 1 {}',
    'function rtf6(): $x {}',
    'interface RtI { function f(): ; }',
    'function rtf7(): "s" {}',
    'function rtf8(): int|; {}',
    '$f = function (): {};',
    '$f = fn(): => 1;',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
?>
--EXPECT--
"function rtf1(): ; {}": syntax error, unexpected token ";" @1
"function rtf2(): {}": syntax error, unexpected token "{" @1
"function rtf3(): ?{}": syntax error, unexpected token "{" @1
"function rtf4(): : int {}": syntax error, unexpected token ":" @1
"function rtf5(): 1 {}": syntax error, unexpected integer "1" @1
"function rtf6(): $x {}": syntax error, unexpected variable "$x" @1
"interface RtI { function f(): ; }": syntax error, unexpected token ";" @1
"function rtf7(): \"s\" {}": syntax error, unexpected double-quoted string "s" @1
"function rtf8(): int|; {}": syntax error, unexpected token ";" @1
"$f = function (): {};": syntax error, unexpected token "{" @1
"$f = fn(): => 1;": syntax error, unexpected token "=>" @1
