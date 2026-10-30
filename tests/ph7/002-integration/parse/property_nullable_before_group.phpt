--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A group after a property type's `?` is php's error at its `(`, ahead of the group's contents
--FILE--
<?php
foreach ([
    'class F1 { public static ? ( self $i = null ; }',
    'class F2 { public ? ( A $i ; }',
    'class F3 { protected readonly ? ( A & B ) $i ; }',
    'class F4 { public ?; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"class F1 { public static ? ( self $i = null ; }": syntax error, unexpected token "("
"class F2 { public ? ( A $i ; }": syntax error, unexpected token "("
"class F3 { protected readonly ? ( A & B ) $i ; }": syntax error, unexpected token "("
"class F4 { public ?; }": syntax error, unexpected token ";"
