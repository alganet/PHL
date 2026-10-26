--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A use statement is parsed whole before any of its imports is refused
--FILE--
<?php
foreach ([
    'use mixed, 1;',
    'use A\B, A\B, 1;',
    'use Foo, self as;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"use mixed, 1;": syntax error, unexpected integer "1", expecting identifier or fully qualified name or namespaced name @1
"use A\\B, A\\B, 1;": syntax error, unexpected integer "1", expecting identifier or fully qualified name or namespaced name @1
"use Foo, self as;": syntax error, unexpected token ";", expecting identifier @1
