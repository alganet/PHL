--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A qualified name written together is named whole, as the one token php's scanner reads
--FILE--
<?php
foreach ([
    'try {} catch \A\B $e ) {}',
    '1 \A\B\C;',
    '1 A\B;',
    '1 namespace\B;',
    'echo 1 \A;',
    'function D\e() {}',
    'class A\B {}',
    'final class F\G {}',
    'enum E\F {}',
    'const A\B = 1;',
    'function g() { goto A\B; }',
    'namespace N\M; echo __NAMESPACE__, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"try {} catch \\A\\B $e ) {}": syntax error, unexpected fully qualified name "\A\B", expecting "(" @1
"1 \\A\\B\\C;": syntax error, unexpected fully qualified name "\A\B\C" @1
"1 A\\B;": syntax error, unexpected namespaced name "A\B" @1
"1 namespace\\B;": syntax error, unexpected namespace-relative name "namespace\B" @1
"echo 1 \\A;": syntax error, unexpected fully qualified name "\A", expecting "," or ";" @1
"function D\\e() {}": syntax error, unexpected namespaced name "D\e", expecting "(" @1
"class A\\B {}": syntax error, unexpected namespaced name "A\B", expecting identifier @1
"final class F\\G {}": syntax error, unexpected namespaced name "F\G", expecting identifier @1
"enum E\\F {}": syntax error, unexpected namespaced name "E\F", expecting identifier @1
"const A\\B = 1;": syntax error, unexpected namespaced name "A\B", expecting identifier @1
"function g() { goto A\\B; }": syntax error, unexpected namespaced name "A\B", expecting identifier @1
N\M
