--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A quoted string the input ends inside, in a block's later PHP chunk, wants what the scanner was waiting for
--FILE--
<?php
foreach ([
    'if (1): ?>x<?php else: "endif;',
    'if (1): ?>x<?php else: echo "endif;',
    'while (1): ?>x<?php "abc',
    'if (1): ?>x<?php else: echo \'endif;',
    'if (1): ?>x<?php else: echo 1 "a',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"if (1): ?>x<?php else: \"endif;": syntax error, unexpected end of file, expecting variable or "${" or "{$" @1
"if (1): ?>x<?php else: echo \"endif;": syntax error, unexpected end of file, expecting variable or "${" or "{$" @1
"while (1): ?>x<?php \"abc": syntax error, unexpected end of file, expecting variable or "${" or "{$" @1
"if (1): ?>x<?php else: echo 'endif;": syntax error, unexpected string content "endif;" @1
"if (1): ?>x<?php else: echo 1 \"a": syntax error, unexpected double-quote mark, expecting "," or ";" @1
