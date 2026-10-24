--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A statement with no semicolon before its block's closing brace is php's parse error at the brace
--FILE--
<?php
foreach ([
    'function bcf1() { return 1 }',
    'if (1) { echo 1 }',
    'if (1) { echo 1, 2 }',
    'if (1) { $a++ }',
    'while (0) { $a = [1, 2] }',
    'if (1) { f() }',
    'class BcA { function f() { return 1 } }',
    'if (1) { unset($a) }',
    'if (1) { break }',
    'if (1) { unset($a }',
    'function bcf2() { switch (1): case 1: }',
    'if (1) { if (2) { echo 3; } } echo "ran", "\n";',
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
"function bcf1() { return 1 }": syntax error, unexpected token "}", expecting ";" @1
"if (1) { echo 1 }": syntax error, unexpected token "}", expecting "," or ";" @1
"if (1) { echo 1, 2 }": syntax error, unexpected token "}", expecting "," or ";" @1
"if (1) { $a++ }": syntax error, unexpected token "}" @1
"while (0) { $a = [1, 2] }": syntax error, unexpected token "}" @1
"if (1) { f() }": syntax error, unexpected token "}" @1
"class BcA { function f() { return 1 } }": syntax error, unexpected token "}", expecting ";" @1
"if (1) { unset($a) }": syntax error, unexpected token "}", expecting ";" @1
"if (1) { break }": syntax error, unexpected token "}", expecting ";" @1
"if (1) { unset($a }": Unclosed '(' does not match '}' @1
"function bcf2() { switch (1): case 1: }": syntax error, unexpected token "}", expecting "endswitch" or "case" or "default" @1
3ran
"if (1) { if (2) { echo 3; } } echo \"ran\", \"\\n\";": ran
