--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A quoted string is no constant name to const
--FILE--
<?php
foreach ([
    'const "C" = 1;',
    "const 'D' = 1;",
    'const A1 = 1 , "E" = A1 * 2 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
var_dump(defined('C'), defined('A1'));
const K = 1, L = K + 1;
echo L, "\n";
--EXPECT--
"const \"C\" = 1;": syntax error, unexpected double-quoted string "C", expecting identifier @1
"const 'D' = 1;": syntax error, unexpected single-quoted string "D", expecting identifier @1
"const A1 = 1 , \"E\" = A1 * 2 ;": syntax error, unexpected double-quoted string "E", expecting identifier @1
bool(false)
bool(false)
2
