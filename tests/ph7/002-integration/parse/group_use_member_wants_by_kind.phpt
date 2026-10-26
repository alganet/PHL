--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A group use member names what it wanted after its kind word or a comma
--FILE--
<?php
foreach ([
    'use A\{function static};',
    'use A\{B, const array};',
    'use A\{function };',
    'use A\{function namespace\X};',
    'use A\{B, namespace\X};',
    'use A\{1};',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"use A\\{function static};": syntax error, unexpected token "static", expecting identifier or namespaced name @1
"use A\\{B, const array};": syntax error, unexpected token "array", expecting identifier or namespaced name @1
"use A\\{function };": syntax error, unexpected token "}", expecting identifier or namespaced name @1
"use A\\{function namespace\\X};": syntax error, unexpected namespace-relative name "namespace\X", expecting identifier or namespaced name @1
"use A\\{B, namespace\\X};": syntax error, unexpected namespace-relative name "namespace\X", expecting "}" @1
"use A\\{1};": syntax error, unexpected integer "1", expecting identifier or namespaced name or "function" or "const" @1
