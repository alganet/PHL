--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A name, literal or class constant after a by-reference `&` is only a variable's base, and the token after it wants the dereference
--FILE--
<?php
foreach ([
    '$a = [ & A ];',
    '$a = [1, & "s", 2];',
    '$a = array( 1 => & __LINE__ );',
    '$a = [ & [1] ];',
    '$a = [ & A::B ];',
    '$a = [ & $c::B ];',
    '$a = [ & A::class ];',
    'foreach ($y as & self) {}',
    'foreach ($y as $k => & int) {}',
    'foreach ($y as & namespace\A) {}',
    'foreach ($y as static) {}',
    'foreach ($y as & static) {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class K { public static $s = [1]; }
$a = [ & K::$s, & K::$s[0] ];
$a[1] = 9;
echo K::$s[0], "\n";
--EXPECT--
"$a = [ & A ];": syntax error, unexpected token "]", expecting "->" or "?->" or "[" @1
"$a = [1, & \"s\", 2];": syntax error, unexpected token ",", expecting "->" or "?->" or "[" @1
"$a = array( 1 => & __LINE__ );": syntax error, unexpected token ")", expecting "->" or "?->" or "[" @1
"$a = [ & [1] ];": syntax error, unexpected token "]", expecting "->" or "?->" or "[" @1
"$a = [ & A::B ];": syntax error, unexpected token "]", expecting "->" or "?->" or "[" @1
"$a = [ & $c::B ];": syntax error, unexpected token "]", expecting "->" or "?->" or "[" @1
"$a = [ & A::class ];": syntax error, unexpected token "]", expecting "->" or "?->" or "[" @1
"foreach ($y as & self) {}": syntax error, unexpected token ")", expecting "->" or "?->" or "[" @1
"foreach ($y as $k => & int) {}": syntax error, unexpected token ")", expecting "->" or "?->" or "[" @1
"foreach ($y as & namespace\\A) {}": syntax error, unexpected token ")", expecting "->" or "?->" or "[" @1
"foreach ($y as static) {}": syntax error, unexpected token ")", expecting "::" @1
"foreach ($y as & static) {}": syntax error, unexpected token ")", expecting "::" @1
9
