--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
After a comma in a list that takes a trailing comma, a token that cannot start an element expects ")"
--FILE--
<?php
$codes = [
    'f(1, * 2);',
    '$o->m(1, / 2);',
    'A::m(1, * 2);',
    'new A(1, * 2);',
    'new class(1, * 2) {};',
    'isset($a, * $b);',
    'array(1, * 2);',
    'exit(1, * 2);',
    'f(1, , 2);',
    'isset($a, , $b);',
    'f(,);',
    'f(* 2);',
    'for ($a, * 2;;);',
    'clone(1, * 2);',
    '$x = [1, * 2];',
];
foreach ($codes as $code) {
    try {
        eval($code);
        echo "compiled\n";
    } catch (ParseError $e) {
        echo $code, ' ', $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
f(1, * 2); syntax error, unexpected token "*", expecting ")"
$o->m(1, / 2); syntax error, unexpected token "/", expecting ")"
A::m(1, * 2); syntax error, unexpected token "*", expecting ")"
new A(1, * 2); syntax error, unexpected token "*", expecting ")"
new class(1, * 2) {}; syntax error, unexpected token "*", expecting ")"
isset($a, * $b); syntax error, unexpected token "*", expecting ")"
array(1, * 2); syntax error, unexpected token "*", expecting ")"
exit(1, * 2); syntax error, unexpected token "*", expecting ")"
f(1, , 2); syntax error, unexpected token ",", expecting ")"
isset($a, , $b); syntax error, unexpected token ",", expecting ")"
f(,); syntax error, unexpected token ","
f(* 2); syntax error, unexpected token "*"
for ($a, * 2;;); syntax error, unexpected token "*"
clone(1, * 2); syntax error, unexpected token "*"
$x = [1, * 2]; syntax error, unexpected token "*", expecting "]"
