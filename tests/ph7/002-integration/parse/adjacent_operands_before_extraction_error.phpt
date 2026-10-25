--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two operands side by side are named before a token refused after them
--FILE--
<?php
foreach ([
    '$s "x" . = 1;',
    '$s 1 . = 2;',
    '$o P new class (1) extends = {};',
    '$y $c $a ? $b : ( = ? : $d );',
    'echo "a" "b" . ;',
    '1 + * 2 3;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$s \"x\" . = 1;": syntax error, unexpected double-quoted string "x" @1
"$s 1 . = 2;": syntax error, unexpected integer "1" @1
"$o P new class (1) extends = {};": syntax error, unexpected identifier "P" @1
"$y $c $a ? $b : ( = ? : $d );": syntax error, unexpected variable "$c" @1
"echo \"a\" \"b\" . ;": syntax error, unexpected double-quoted string "b", expecting "," or ";" @1
"1 + * 2 3;": syntax error, unexpected token "*" @1
