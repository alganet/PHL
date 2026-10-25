--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach head left open after a `list()` target wants its `=>` or `)`
--FILE--
<?php
foreach ([
    'foreach ($a as list($x) {}',
    'foreach ($a as $k => list($x) {}',
    'foreach ($a as list($x, list($y)) {}',
    'foreach ($a as [$x] {}',
    'foreach ([[1]] as list($x)) echo $x, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ($a as list($x) {}": syntax error, unexpected token "{", expecting "=>" or ")" @1
"foreach ($a as $k => list($x) {}": syntax error, unexpected token "{", expecting ")" @1
"foreach ($a as list($x, list($y)) {}": syntax error, unexpected token "{", expecting "=>" or ")" @1
"foreach ($a as [$x] {}": syntax error, unexpected token "{", expecting "->" or "?->" or "[" @1
1
