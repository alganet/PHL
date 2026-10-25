--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A shell-exec string where no operand belongs is named by its opening backtick
--FILE--
<?php
foreach ([
    '$a `ls`;',
    'echo `ls` `ls`;',
    'f(1 `ls`);',
    '$a = [1 `ls`];',
    "echo 'a' ``;",
    "echo 1,\n`a\nb` `c`;",
    '`ls` 1;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a `ls`;": syntax error, unexpected token "`" @1
"echo `ls` `ls`;": syntax error, unexpected token "`", expecting "," or ";" @1
"f(1 `ls`);": syntax error, unexpected token "`", expecting ")" @1
"$a = [1 `ls`];": syntax error, unexpected token "`", expecting "]" @1
"echo 'a' ``;": syntax error, unexpected token "`", expecting "," or ";" @1
"echo 1,\n`a\nb` `c`;": syntax error, unexpected token "`", expecting "," or ";" @3
"`ls` 1;": syntax error, unexpected integer "1" @1
