--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma inside a grouping paren names the comma, after what stands before it
--FILE--
<?php
foreach ([
    'echo ($a, $b);',
    'return ($a, $b);',
    'unset(($a, $b));',
    'f((, 1));',
    'for (($i = 0, $j); ;) {}',
    'echo $x[($a, $b)];',
    'echo [(int)($a, $b)];',
    'echo ($a ? (1, 2) : 3);',
    'echo (f(1, 2), 3);',
    'echo (1 2, 3);',
    'echo (1 + * 2, 3);',
    'for ($i = 0, $j = 1; $i < 1; $i++, $j++) { echo ($i + $j) * 2, "\n"; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"echo ($a, $b);": syntax error, unexpected token "," @1
"return ($a, $b);": syntax error, unexpected token "," @1
"unset(($a, $b));": syntax error, unexpected token "," @1
"f((, 1));": syntax error, unexpected token "," @1
"for (($i = 0, $j); ;) {}": syntax error, unexpected token "," @1
"echo $x[($a, $b)];": syntax error, unexpected token "," @1
"echo [(int)($a, $b)];": syntax error, unexpected token "," @1
"echo ($a ? (1, 2) : 3);": syntax error, unexpected token "," @1
"echo (f(1, 2), 3);": syntax error, unexpected token "," @1
"echo (1 2, 3);": syntax error, unexpected integer "2" @1
"echo (1 + * 2, 3);": syntax error, unexpected token "*" @1
2
