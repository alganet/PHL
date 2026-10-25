--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
In a head left open, an operator owed its operand names the closer it meets first
--FILE--
<?php
foreach ([
    'for ( $i = 0 , $j = 1 ; $i < 10 ; $i ++ , $j ( -- ) { }',
    'if ($j(--) {}',
    'while (f(1 +) {}',
    'if (f(!) {}',
    'foreach (f(-) as $v) {}',
    'switch (g([1 *]) {}',
    'for (;;$x::) {}',
    'for (;; f($i++) {}',
    'while (f(new) {}',
    'for ($i = 0; $i < 2; $i++) echo $i; echo "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for ( $i = 0 , $j = 1 ; $i < 10 ; $i ++ , $j ( -- ) { }": syntax error, unexpected token ")" @1
"if ($j(--) {}": syntax error, unexpected token ")" @1
"while (f(1 +) {}": syntax error, unexpected token ")" @1
"if (f(!) {}": syntax error, unexpected token ")" @1
"foreach (f(-) as $v) {}": syntax error, unexpected token ")" @1
"switch (g([1 *]) {}": syntax error, unexpected token "]" @1
"for (;;$x::) {}": syntax error, unexpected token ")" @1
"for (;; f($i++) {}": syntax error, unexpected token "{", expecting ")" @1
"while (f(new) {}": syntax error, unexpected token ")", expecting ":" @1
01
