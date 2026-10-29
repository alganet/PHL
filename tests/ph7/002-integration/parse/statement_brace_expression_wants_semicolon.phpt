--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A return, echo, throw or use whose last token is a body's `}` still owes its `;`
--FILE--
<?php
foreach ([
    'function l1() { return match (1) { 1 => "a" } }',
    'function l2() { return function () {} }',
    'function l3() { return new class {} }',
    'function l4() { echo match (1) { 1 => "a" } }',
    'function l5() { throw new class extends Exception {} }',
    'namespace X { use A\{B, C} }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
function ok() { if (1) { return match (1) { 1 => "a" }; } }
echo ok(), "\n";
--EXPECT--
"function l1() { return match (1) { 1 => \"a\" } }": syntax error, unexpected token "}", expecting ";" @1
"function l2() { return function () {} }": syntax error, unexpected token "}", expecting ";" @1
"function l3() { return new class {} }": syntax error, unexpected token "}", expecting ";" @1
"function l4() { echo match (1) { 1 => \"a\" } }": syntax error, unexpected token "}", expecting "," or ";" @1
"function l5() { throw new class extends Exception {} }": syntax error, unexpected token "}" @1
"namespace X { use A\\{B, C} }": syntax error, unexpected token "}", expecting ";" @1
a
