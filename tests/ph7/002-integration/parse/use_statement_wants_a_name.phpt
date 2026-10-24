--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A use statement with no name where one must start is php's parse error, with the tail its position takes
--FILE--
<?php
foreach ([
    'namespace UsA; use as C;',
    'namespace UsB; use use function D\e;',
    'namespace UsC; use function ;',
    'namespace UsD; use const ;',
    'namespace UsE; use A, ;',
    'namespace UsF; use function A\b, ;',
    'namespace UsG; use A, as C;',
    'namespace UsH; use ;',
    'namespace UsI; use A\B, C\D as E; echo "ok\n";',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
?>
--EXPECT--
"namespace UsA; use as C;": syntax error, unexpected token "as" @1
"namespace UsB; use use function D\\e;": syntax error, unexpected token "use" @1
"namespace UsC; use function ;": syntax error, unexpected token ";", expecting identifier or fully qualified name or namespaced name @1
"namespace UsD; use const ;": syntax error, unexpected token ";", expecting identifier or fully qualified name or namespaced name @1
"namespace UsE; use A, ;": syntax error, unexpected token ";", expecting identifier or fully qualified name or namespaced name @1
"namespace UsF; use function A\\b, ;": syntax error, unexpected token ";", expecting identifier or fully qualified name or namespaced name @1
"namespace UsG; use A, as C;": syntax error, unexpected token "as", expecting identifier or fully qualified name or namespaced name @1
"namespace UsH; use ;": syntax error, unexpected token ";" @1
ok
"namespace UsI; use A\\B, C\\D as E; echo \"ok\\n\";": ran
