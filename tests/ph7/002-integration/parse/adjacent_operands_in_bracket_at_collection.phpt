--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two operands side by side inside a bracket are named before a token refused after them
--FILE--
<?php
foreach ([
    'f($o Bar instanceof 1);',
    'f(1, $a $b . = 2);',
    '($a $b . = 2);',
    '$x[$a $b . = 1];',
    'f($a ? $b $c . = 1);',
    'f(g($a) $b . = 1);',
    'f(1)(2 3 . =);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"f($o Bar instanceof 1);": syntax error, unexpected identifier "Bar", expecting ")" @1
"f(1, $a $b . = 2);": syntax error, unexpected variable "$b", expecting ")" @1
"($a $b . = 2);": syntax error, unexpected variable "$b" @1
"$x[$a $b . = 1];": syntax error, unexpected variable "$b", expecting "]" @1
"f($a ? $b $c . = 1);": syntax error, unexpected variable "$c" @1
"f(g($a) $b . = 1);": syntax error, unexpected variable "$b", expecting ")" @1
"f(1)(2 3 . =);": syntax error, unexpected integer "3", expecting ")" @1
