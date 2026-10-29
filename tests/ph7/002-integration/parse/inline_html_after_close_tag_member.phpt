--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Inline HTML after a `?>` that ended a class member or opened a switch is named as php's token shows it
--FILE--
<?php
foreach ([
    'class C1 { use U ?> x',
    'class C2 { public $a ?> x <?php }',
    'enum E1 { case A ?> x',
    "class C3 { const A = 1 ?> a\nb",
    'switch ($a) { ?> x',
    "switch (\$a) { ?> xx\nyy",
    'switch ($a) { ?> ' . str_repeat('a', 40),
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class C1 { use U ?> x": syntax error, unexpected T_INLINE_HTML " x", expecting "function" @1
"class C2 { public $a ?> x <?php }": syntax error, unexpected T_INLINE_HTML " x ", expecting "function" @1
"enum E1 { case A ?> x": syntax error, unexpected T_INLINE_HTML " x", expecting "function" @1
"class C3 { const A = 1 ?> a\nb": syntax error, unexpected T_INLINE_HTML " a", expecting "function" @2
"switch ($a) { ?> x": syntax error, unexpected T_INLINE_HTML " x", expecting "case" or "default" or "}" @1
"switch ($a) { ?> xx\nyy": syntax error, unexpected T_INLINE_HTML " xx", expecting "case" or "default" or "}" @2
"switch ($a) { ?> aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa": syntax error, unexpected T_INLINE_HTML " aaaaaaaaaaaaaaaaaaaaaaaaaaaaa...", expecting "case" or "default" or "}" @1
