--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A switch's `default` is followed by its `:` or php's parse error
--FILE--
<?php
foreach ([
    'switch ($a) { default default : echo 2; }',
    'switch ($a) { default 1: }',
    'switch ($a) { default }',
    'switch ($a): default x: endswitch;',
    'switch (2) { case 1: echo 1; default: echo "e\n"; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"switch ($a) { default default : echo 2; }": syntax error, unexpected token "default", expecting ":" or ";" @1
"switch ($a) { default 1: }": syntax error, unexpected integer "1", expecting ":" or ";" @1
"switch ($a) { default }": syntax error, unexpected token "}", expecting ":" or ";" @1
"switch ($a): default x: endswitch;": syntax error, unexpected identifier "x", expecting ":" or ";" @1
e
