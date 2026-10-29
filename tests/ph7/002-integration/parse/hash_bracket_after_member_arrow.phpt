--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
After `->` a `#[` opens a line comment, as php's scanner reads it; after `::` or a bare `static` it is a stray group
--FILE--
<?php
class O { public $p = 5; }
$o = new O;
echo $o->#[A]
p, "\n";
echo $o?->#[B] x
p, "\n";
foreach ([
    '$x = $o::#[A] C;',
    '$f = static #[A] fn() => 1;',
    'function g() { return yield static #[A] :: class ; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
5
5
"$x = $o::#[A] C;": syntax error, unexpected token "#[" @1
"$f = static #[A] fn() => 1;": syntax error, unexpected token "#[", expecting "::" @1
"function g() { return yield static #[A] :: class ; }": syntax error, unexpected token "#[", expecting "::" @1
