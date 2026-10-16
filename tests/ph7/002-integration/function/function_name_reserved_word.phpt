--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A keyword cannot name a function: php's parse error, naming the token
--DESCRIPTION--
php's scanner lexes its reserved words -- `echo`, `list`, `array`, `match`, `isset`,
`die`, the magic constants, `__halt_compiler`... -- as tokens, and `function`
followed by one is a parse error wanting the `(` of an anonymous function. This
engine let most of them name a function (and refused the rest as a redeclared
builtin). `readonly`, `enum`, `self` and `int` stay valid names.
--FILE--
<?php
/* A word php's scanner lexes as a keyword cannot name a function -- its grammar
 * wants the `(` of an anonymous function there -- while `readonly`, `enum`, `self`
 * or `int` can. php names the token as it knows it: `die` is "exit", a magic
 * constant in upper case. */
foreach (['echo', 'ECHO', 'list', 'array', 'match', 'fn', 'static', 'isset', 'print',
          'include_once', 'die', 'Exit', '__LINE__', '__Dir__', '__halt_compiler',
          'readonly', 'enum', 'self', 'int', 'mixed', 'integer'] as $w) {
    try {
        eval("function $w() { return '$w ok'; } echo $w(), \"\\n\";");
    } catch (ParseError $e) {
        echo "$w: ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
echo: syntax error, unexpected token "echo", expecting "("
ECHO: syntax error, unexpected token "echo", expecting "("
list: syntax error, unexpected token "list", expecting "("
array: syntax error, unexpected token "array", expecting "("
match: syntax error, unexpected token "match", expecting "("
fn: syntax error, unexpected token "fn", expecting "("
static: syntax error, unexpected token "static", expecting "("
isset: syntax error, unexpected token "isset", expecting "("
print: syntax error, unexpected token "print", expecting "("
include_once: syntax error, unexpected token "include_once", expecting "("
die: syntax error, unexpected token "exit", expecting "("
Exit: syntax error, unexpected token "exit", expecting "("
__LINE__: syntax error, unexpected token "__LINE__", expecting "("
__Dir__: syntax error, unexpected token "__DIR__", expecting "("
__halt_compiler: syntax error, unexpected token "__halt_compiler", expecting "("
readonly ok
enum ok
self ok
int ok
mixed ok
integer ok
