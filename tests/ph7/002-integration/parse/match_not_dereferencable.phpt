--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A match expression is not dereferencable: a call, subscript or member access on it is refused
--FILE--
<?php
foreach ([
    'echo match(1) { default => "strlen" }("ab");',
    'echo match(1) { default => [1, 2] }[1];',
    'echo match(1) { default => new ArrayObject }->count();',
    'echo match(1) { default => 1 }?->x;',
    'echo match(1) { default => "X" }::class;',
    'f(match(1) { default => [1] }[0]);',
    'echo match(1) { default => match(2) { default => [7] } }[0];',
    'echo (match(1) { default => [1, 2] })[1], match(1) { default => [[8]][0][0] }, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"echo match(1) { default => \"strlen\" }(\"ab\");": syntax error, unexpected token "(", expecting "," or ";" @1
"echo match(1) { default => [1, 2] }[1];": syntax error, unexpected token "[", expecting "," or ";" @1
"echo match(1) { default => new ArrayObject }->count();": syntax error, unexpected token "->", expecting "," or ";" @1
"echo match(1) { default => 1 }?->x;": syntax error, unexpected token "?->", expecting "," or ";" @1
"echo match(1) { default => \"X\" }::class;": syntax error, unexpected token "::", expecting "," or ";" @1
"f(match(1) { default => [1] }[0]);": syntax error, unexpected token "[", expecting ")" @1
"echo match(1) { default => match(2) { default => [7] } }[0];": syntax error, unexpected token "[", expecting "," or ";" @1
28
