--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A magic constant, like the other words php reserves, names nothing
--FILE--
<?php
foreach ([
    '$x = 1 __LINE__;',
    'function f1( int|__dir__ $x ) {}',
    'class __CLASS__ {}',
    'interface __halt_compiler {}',
    'enum __Line__ {}',
    'const __NAMESPACE__ = 1;',
    'const readonly = 1;',
    'use X as __LINE__;',
    'use function X as __halt_compiler;',
    'use new;',
    'use X, __FILE__;',
    'use const callable;',
    'goto __METHOD__;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo __LINE__, " ", strlen(__FILE__) > 0 ? "file" : "", "\n";
--EXPECT--
"$x = 1 __LINE__;": syntax error, unexpected token "__LINE__" @1
"function f1( int|__dir__ $x ) {}": syntax error, unexpected token "__DIR__" @1
"class __CLASS__ {}": syntax error, unexpected token "__CLASS__", expecting identifier @1
"interface __halt_compiler {}": syntax error, unexpected token "__halt_compiler", expecting identifier @1
"enum __Line__ {}": syntax error, unexpected token "__LINE__", expecting identifier @1
"const __NAMESPACE__ = 1;": syntax error, unexpected token "__NAMESPACE__", expecting identifier @1
"const readonly = 1;": syntax error, unexpected token "readonly", expecting identifier @1
"use X as __LINE__;": syntax error, unexpected token "__LINE__", expecting identifier @1
"use function X as __halt_compiler;": syntax error, unexpected token "__halt_compiler", expecting identifier @1
"use new;": syntax error, unexpected token "new" @1
"use X, __FILE__;": syntax error, unexpected token "__FILE__", expecting identifier or fully qualified name or namespaced name @1
"use const callable;": syntax error, unexpected token "callable", expecting identifier or fully qualified name or namespaced name @1
"goto __METHOD__;": syntax error, unexpected token "__METHOD__", expecting identifier @1
23 file
