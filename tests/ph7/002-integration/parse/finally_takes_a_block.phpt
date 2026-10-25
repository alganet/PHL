--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`finally` is followed by its block, or php's parse error
--FILE--
<?php
foreach ([
    'try {} finally finally {}',
    'try {} finally 1 {}',
    'try {} finally;',
    'try {} catch (E $e) {} finally;',
    'function f() { try {} finally }',
    'try {} finally',
    'function g() { try { return 1; } finally { echo "f"; } } echo g(), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"try {} finally finally {}": syntax error, unexpected token "finally", expecting "{" @1
"try {} finally 1 {}": syntax error, unexpected integer "1", expecting "{" @1
"try {} finally;": syntax error, unexpected token ";", expecting "{" @1
"try {} catch (E $e) {} finally;": syntax error, unexpected token ";", expecting "{" @1
"function f() { try {} finally }": syntax error, unexpected token "}", expecting "{" @1
"try {} finally": syntax error, unexpected end of file, expecting "{" @1
f1
