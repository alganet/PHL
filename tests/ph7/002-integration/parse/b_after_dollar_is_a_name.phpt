--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A b right after a $ or -> is a name, not the binary-string prefix of a quote after it
--FILE--
<?php
foreach ([
    'echo $b"x;',
    'f($b"x);',
    'if ($a): elseif ($b"): endif;',
    '$o->b"x";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo b"bin", B'ary', "\n";
--EXPECT--
"echo $b\"x;": syntax error, unexpected double-quote mark, expecting "," or ";" @1
"f($b\"x);": syntax error, unexpected double-quote mark, expecting ")" @1
"if ($a): elseif ($b\"): endif;": syntax error, unexpected double-quote mark @1
"$o->b\"x\";": syntax error, unexpected double-quoted string "x" @1
binary
