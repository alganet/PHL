--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group before an empty statement is php's parse error at its `;`
--FILE--
<?php
foreach ([
    'echo 1; #[A] ;',
    'a: #[A] ;',
    'function f() {} #[A] ;',
    'echo 1;; echo 2, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"echo 1; #[A] ;": syntax error, unexpected token ";" @1
"a: #[A] ;": syntax error, unexpected token ";" @1
"function f() {} #[A] ;": syntax error, unexpected token ";" @1
12
