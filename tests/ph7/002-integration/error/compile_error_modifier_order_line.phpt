--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A member modifier run is judged in written order against its target, on the line of the token after it
--FILE--
<?php
$codes = [
    "class A {\npublic\npublic\nfunction f() {}\n}",
    "class A {\nstatic\nstatic\nconst X = 1;\n}",
    "class A {\nabstract\nabstract\nconst X = 1;\n}",
    "class A {\nreadonly\nreadonly\nconst X = 1;\n}",
    "class A {\nstatic readonly\nconst X = 1;\n}",
    "abstract class A {\nreadonly\nreadonly\nfunction f() {}\n}",
    "abstract class A {\npublic(set)\nprivate(set)\nfunction f() {}\n}",
    "abstract class A {\npublic(set)\nprivate(set)\nint \$x;\n}",
    "abstract class A {\nfinal\nfinal\nint \$x;\n}",
    "abstract class A {\nabstract\nfinal\nfunction f();\n}",
    "abstract class A {\nfinal abstract static\nint \$x;\n}",
    "abstract class A {\npublic\n\nstatic\n\nstatic\nfunction f() {}\n}",
    "class A {\npublic public\nvar \$x;\n}",
    "class A {\npublic\nvar \$x;\n}",
    "class A { function __construct(\nstatic\nstatic\nint \$x) {} }",
    "class A { function __construct(\nreadonly\nreadonly\nint \$x) {} }",
    "class A { function __construct(\nfinal\nabstract\nint \$x) {} }",
    "class A { function __construct(\npublic\nprivate\nint \$x) {} }",
];
foreach ($codes as $code) {
    try {
        eval($code);
        echo "compiled\n";
    } catch (CompileError $e) {
        echo get_class($e), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
?>
--EXPECT--
CompileError: Multiple access type modifiers are not allowed @4
CompileError: Cannot use the static modifier on a class constant @4
CompileError: Cannot use the abstract modifier on a class constant @4
CompileError: Cannot use the readonly modifier on a class constant @4
CompileError: Cannot use the static modifier on a class constant @3
CompileError: Cannot use the readonly modifier on a method @4
CompileError: Cannot use the public(set) modifier on a method @4
CompileError: Multiple access type modifiers are not allowed @4
CompileError: Multiple final modifiers are not allowed @4
CompileError: Cannot use the final modifier on an abstract method @4
CompileError: Cannot use the final modifier on an abstract property @3
CompileError: Multiple static modifiers are not allowed @7
CompileError: Multiple access type modifiers are not allowed @3
ParseError: syntax error, unexpected token "var", expecting variable @3
CompileError: Cannot use the static modifier on a parameter @4
CompileError: Multiple readonly modifiers are not allowed @4
CompileError: Cannot use the abstract modifier on a parameter @4
CompileError: Multiple access type modifiers are not allowed @4
