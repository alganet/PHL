--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A member operator after an operand that takes none is named before the member name it lacks
--FILE--
<?php
foreach ([
    'echo __FUNCTION__ :: , 1;',
    'echo __LINE__ :: ;',
    'echo 1.5 :: ;',
    'echo "s" :: ;',
    'echo [1] -> ;',
    'echo __DIR__ ?-> ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"echo __FUNCTION__ :: , 1;": syntax error, unexpected token "::", expecting "," or ";" @1
"echo __LINE__ :: ;": syntax error, unexpected token "::", expecting "," or ";" @1
"echo 1.5 :: ;": syntax error, unexpected token "::", expecting "," or ";" @1
"echo \"s\" :: ;": syntax error, unexpected token ";" @1
"echo [1] -> ;": syntax error, unexpected token ";", expecting identifier or variable or "{" or "$" @1
"echo __DIR__ ?-> ;": syntax error, unexpected token ";", expecting identifier or variable or "{" or "$" @1
