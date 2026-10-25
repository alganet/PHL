--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A use alias written as a qualified name is named whole, wanting an identifier
--FILE--
<?php
foreach ([
    'use C as A\B;',
    'use function D\e as f\g;',
    'use const X\Y as Z\W;',
    'use C as A, D as B\C;',
    'use A\{B as C\D};',
    'use C as namespace\B;',
    'use C as \B;',
    'use C as A; echo "one name compiles\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"use C as A\\B;": syntax error, unexpected namespaced name "A\B", expecting identifier @1
"use function D\\e as f\\g;": syntax error, unexpected namespaced name "f\g", expecting identifier @1
"use const X\\Y as Z\\W;": syntax error, unexpected namespaced name "Z\W", expecting identifier @1
"use C as A, D as B\\C;": syntax error, unexpected namespaced name "B\C", expecting identifier @1
"use A\\{B as C\\D};": syntax error, unexpected namespaced name "C\D", expecting identifier @1
"use C as namespace\\B;": syntax error, unexpected namespace-relative name "namespace\B", expecting identifier @1
"use C as \\B;": syntax error, unexpected fully qualified name "\B", expecting identifier @1
one name compiles
