--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An import the input ends right after its as wants the alias
--FILE--
<?php
foreach ([
    'use function D\e as',
    'use const D\E as',
    'use D\e, F as',
    'use D\e as X',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"use function D\\e as": syntax error, unexpected end of file, expecting identifier @1
"use const D\\E as": syntax error, unexpected end of file, expecting identifier @1
"use D\\e, F as": syntax error, unexpected end of file, expecting identifier @1
"use D\\e as X": syntax error, unexpected end of file, expecting "," or ";" @1
