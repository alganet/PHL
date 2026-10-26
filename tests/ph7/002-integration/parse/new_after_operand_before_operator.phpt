--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A new or clone right after an operand is named before the operator after it
--FILE--
<?php
foreach ([
    '$t new = static ;',
    'echo $a new = 1;',
    'f(1, $a new = 1);',
    '$x = [$a new = 1];',
    '$a clone * 1;',
    'echo 1, new = 1;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$t new = static ;": syntax error, unexpected token "new" @1
"echo $a new = 1;": syntax error, unexpected token "new", expecting "," or ";" @1
"f(1, $a new = 1);": syntax error, unexpected token "new", expecting ")" @1
"$x = [$a new = 1];": syntax error, unexpected token "new", expecting "]" @1
"$a clone * 1;": syntax error, unexpected token "clone" @1
"echo 1, new = 1;": syntax error, unexpected token "=", expecting "class" @1
