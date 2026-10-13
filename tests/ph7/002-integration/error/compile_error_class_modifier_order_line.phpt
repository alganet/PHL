--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class modifier run is judged in written order, naming the offending modifier in lowercase on its own line
--FILE--
<?php
$codes = [
    "abstract\n\nfinal\n\nclass A {}",
    "final\nabstract\nfinal\nclass A {}",
    "abstract\nfinal\nabstract\nclass A {}",
    "final\nreadonly\nabstract\nclass A {}",
    "readonly\nFINAL\nFINAL\nclass A {}",
    "Abstract\nABSTRACT\nclass A {}",
    "READONLY\nreadonly\nclass A {}",
    "final\nabstract\nx;",
    "final abstract\nclass A extends {}",
    "final\nclass A extends {}",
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
CompileError: Cannot use the final modifier on an abstract class @3
CompileError: Cannot use the final modifier on an abstract class @2
CompileError: Cannot use the final modifier on an abstract class @2
CompileError: Cannot use the final modifier on an abstract class @3
CompileError: Multiple final modifiers are not allowed @3
CompileError: Multiple abstract modifiers are not allowed @2
CompileError: Multiple readonly modifiers are not allowed @2
CompileError: Cannot use the final modifier on an abstract class @2
CompileError: Cannot use the final modifier on an abstract class @1
ParseError: syntax error, unexpected token "{" @2
