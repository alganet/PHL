--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `...` makes a first-class callable only as a call's whole argument list
--FILE--
<?php
foreach ([
    'f(1, ...);',
    'f(a: 1, b: 2, ...);',
    '$o->m(1, ...);',
    'f(a: ...);',
    'f(a: ...$x);',
    '$x = (...);',
    'echo (...);',
    '$f = print(...);',
    '$callable = "strlen"; $g = $callable(...); $h = clone(...); echo $g("ab"), $h(new stdClass) instanceof stdClass ? "c" : "-", "\n";',
    '$f = strlen(...); $c = "strlen"; $d = $c(...); $e = "strlen"(...); echo $f("abc"), $d("xy"), $e("z"), "\n";',
    'class K { static function s($x) { return $x * 2; } } $h = K::s(...); $z = (function () { return 6; })(...); echo $h(2), $z(), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"f(1, ...);": syntax error, unexpected token ")" @1
"f(a: 1, b: 2, ...);": syntax error, unexpected token ")" @1
"$o->m(1, ...);": syntax error, unexpected token ")" @1
"f(a: ...);": syntax error, unexpected token "..." @1
"f(a: ...$x);": syntax error, unexpected token "..." @1
"$x = (...);": syntax error, unexpected token "..." @1
"echo (...);": syntax error, unexpected token "..." @1
"$f = print(...);": syntax error, unexpected token "..." @1
2c
321
46
