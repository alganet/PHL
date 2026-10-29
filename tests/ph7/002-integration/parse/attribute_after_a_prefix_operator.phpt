--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group after an operator no closure follows is php's parse error at its `#[`
--FILE--
<?php
foreach ([
    'while ($i-- #[A]) ;',
    'f($i++ #[A]);',
    '$x = [$i-- #[A]];',
    '$x = -- #[A] $i;',
    '$x = ++ #[A] fn() => 1;',
    '$x = & #[A] $i;',
    '$x =& #[A] $i;',
    '$x = $i instanceof #[A] B;',
    '$x = new #[A] A;',
    '$x = new #[A] static;',
    '$x = $$#[A] a;',
    '$x = $#[A] {"a"};',
    'f(... #[A] $i);',
    '$x = [1, ... #[A] $i];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$o = new #[A] class {};
echo is_object($o) ? "anonymous class\n" : "?\n";
$i = 1;
echo $i-- + 1, "\n";
--EXPECT--
"while ($i-- #[A]) ;": syntax error, unexpected token "#[" @1
"f($i++ #[A]);": syntax error, unexpected token "#[", expecting ")" @1
"$x = [$i-- #[A]];": syntax error, unexpected token "#[", expecting "]" @1
"$x = -- #[A] $i;": syntax error, unexpected token "#[" @1
"$x = ++ #[A] fn() => 1;": syntax error, unexpected token "#[" @1
"$x = & #[A] $i;": syntax error, unexpected token "#[" @1
"$x =& #[A] $i;": syntax error, unexpected token "#[" @1
"$x = $i instanceof #[A] B;": syntax error, unexpected token "#[" @1
"$x = new #[A] A;": syntax error, unexpected identifier "A", expecting "class" @1
"$x = new #[A] static;": syntax error, unexpected token "static", expecting "class" @1
"$x = $$#[A] a;": syntax error, unexpected token "#[", expecting variable or "{" or "$" @1
"$x = $#[A] {\"a\"};": syntax error, unexpected token "#[", expecting variable or "{" or "$" @1
"f(... #[A] $i);": syntax error, unexpected variable "$i", expecting "function" or "fn" or "static" or "#[" @1
"$x = [1, ... #[A] $i];": syntax error, unexpected variable "$i", expecting "function" or "fn" or "static" or "#[" @1
anonymous class
2
