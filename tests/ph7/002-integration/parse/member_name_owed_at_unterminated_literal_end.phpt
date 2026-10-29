--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A literal left open that ends right after `->` names the token wanting the member's name
--FILE--
<?php
foreach ([
    '[ $s = "x $a->b" -> ;',
    '[ $s ?-> ;',
    '[ A :: ;',
    'array( $s -> ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"[ $s = \"x $a->b\" -> ;": syntax error, unexpected token ";", expecting identifier or variable or "{" or "$" @1
"[ $s ?-> ;": syntax error, unexpected token ";", expecting identifier or variable or "{" or "$" @1
"[ A :: ;": syntax error, unexpected token ";" @1
"array( $s -> ;": syntax error, unexpected token ";", expecting identifier or variable or "{" or "$" @1
