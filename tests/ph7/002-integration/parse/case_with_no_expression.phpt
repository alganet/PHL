--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `case` with no expression is php's parse error at the token after it
--FILE--
<?php
foreach ([
    'switch (1) { case : echo 1; }',
    'switch (1) { case ; echo 1; }',
    'switch (1): case : endswitch;',
    'switch (1) { case 1: case : }',
    'switch (2) { case 1: echo "a"; case 2: echo "b"; } echo "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"switch (1) { case : echo 1; }": syntax error, unexpected token ":" @1
"switch (1) { case ; echo 1; }": syntax error, unexpected token ";" @1
"switch (1): case : endswitch;": syntax error, unexpected token ":" @1
"switch (1) { case 1: case : }": syntax error, unexpected token ":" @1
b
