--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word where an operand belongs is a parse error, never a constant
--DESCRIPTION--
Each of php's reserved words is a token of its own, so where the grammar wants
an operand it is never a constant name. A word that opens no operand is named
itself, with the tail of the position it stands in (an array's `]`, a bare
return's `;`); a word that opens a construct names the token after it, with
what that construct needed there: `(` after array/list/isset/empty/eval/match/
readonly/fn/function, a class after `new`, any operand after print/include/
require/clone/throw. At the start of a call's argument a word may still be a
named-argument label, so what it needed there is `:`. Words this lexer reads as
an identifier or an operator (`callable`, `and`, `xor`) say the same at the
head of a statement as the keyword ones, and php's scanner refuses a stray
closer before its parser sees it.
--FILE--
<?php
$cases = [
    '$x = abstract;', '$x = ABSTRACT;', '$x = callable;', '$x = and;', 'echo 1 + instanceof;',
    '$x = [1, class];', '$x = $a[trait];', 'return interface;', 'echo try;',
    '$x = array;', '$x = isset 1;', '$x = list;', '$x = readonly;', '$x = match;', '$x = fn;', '$x = function;',
    '$x = new;', '$x = new 1;', 'echo new "a";', '$x = new new Foo;', '$x = new and;', '$x = new die;',
    '$x = new list;', '$x = new readonly;',
    '$x = print;', '$x = include;', '$x = clone;', '$x = throw;', 'throw;', 'print;', 'require_once;',
    'f(abstract);', 'f(1, print);', '$o->m(new);', 'f(list 1);', 'f(static);', 'f(fn);', 'f(__halt_compiler);', 'f(1, __halt_compiler);',
    '$x = $a ? class : 1;', '$x = $a ? list : 1;', 'callable;', 'and;', 'XOR;',
    '$x = print ]', 'f(print ]',
];
foreach ($cases as $c) {
    try { eval($c); echo "compiled: $c\n"; }
    catch (ParseError $e) { echo str_pad($c, 24), $e->getMessage(), "\n"; }
}
?>
--EXPECT--
$x = abstract;          syntax error, unexpected token "abstract"
$x = ABSTRACT;          syntax error, unexpected token "abstract"
$x = callable;          syntax error, unexpected token "callable"
$x = and;               syntax error, unexpected token "and"
echo 1 + instanceof;    syntax error, unexpected token "instanceof"
$x = [1, class];        syntax error, unexpected token "class", expecting "]"
$x = $a[trait];         syntax error, unexpected token "trait", expecting "]"
return interface;       syntax error, unexpected token "interface", expecting ";"
echo try;               syntax error, unexpected token "try"
$x = array;             syntax error, unexpected token ";", expecting "("
$x = isset 1;           syntax error, unexpected integer "1", expecting "("
$x = list;              syntax error, unexpected token ";", expecting "("
$x = readonly;          syntax error, unexpected token ";", expecting "("
$x = match;             syntax error, unexpected token ";", expecting "("
$x = fn;                syntax error, unexpected token ";", expecting "("
$x = function;          syntax error, unexpected token ";", expecting "("
$x = new;               syntax error, unexpected token ";", expecting "class"
$x = new 1;             syntax error, unexpected integer "1", expecting "class"
echo new "a";           syntax error, unexpected double-quoted string "a", expecting "class"
$x = new new Foo;       syntax error, unexpected token "new", expecting "class"
$x = new and;           syntax error, unexpected token "and", expecting "class"
$x = new die;           syntax error, unexpected token "exit", expecting "class"
$x = new list;          syntax error, unexpected token "list", expecting "class"
$x = new readonly;      syntax error, unexpected token ";", expecting "class"
$x = print;             syntax error, unexpected token ";"
$x = include;           syntax error, unexpected token ";"
$x = clone;             syntax error, unexpected token ";"
$x = throw;             syntax error, unexpected token ";"
throw;                  syntax error, unexpected token ";"
print;                  syntax error, unexpected token ";"
require_once;           syntax error, unexpected token ";"
f(abstract);            syntax error, unexpected token ")", expecting ":"
f(1, print);            syntax error, unexpected token ")", expecting ":"
$o->m(new);             syntax error, unexpected token ")", expecting ":"
f(list 1);              syntax error, unexpected integer "1", expecting ":"
f(static);              syntax error, unexpected token ")", expecting ":"
f(fn);                  syntax error, unexpected token ")", expecting "("
f(__halt_compiler);     syntax error, unexpected token "__halt_compiler"
f(1, __halt_compiler);  syntax error, unexpected token "__halt_compiler", expecting ")"
$x = $a ? class : 1;    syntax error, unexpected token "class"
$x = $a ? list : 1;     syntax error, unexpected token ":", expecting "("
callable;               syntax error, unexpected token "callable", expecting end of file
and;                    syntax error, unexpected token "and", expecting end of file
XOR;                    syntax error, unexpected token "xor", expecting end of file
$x = print ]            Unmatched ']'
f(print ]               Unclosed '(' does not match ']'
