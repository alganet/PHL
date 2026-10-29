--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A catch header missing its ( is named before a group in it
--FILE--
<?php
foreach ([
    'try { } catch E | F $e #[A] ) { }',
    'try { } catch #[A] E ) { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"try { } catch E | F $e #[A] ) { }": syntax error, unexpected identifier "E", expecting "(" @1
"try { } catch #[A] E ) { }": syntax error, unexpected token "#[", expecting "(" @1
