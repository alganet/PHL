--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A statement's head word that is not followed by what it needs names the token there
--DESCRIPTION--
php's grammar decides from a statement's first word which token may come next:
a modifier run wants another modifier or `class`, a class-like keyword a name,
`fn` its `(`, `global` a variable, `try` its block, `unset` its `(`, `use` a
name; a class-like header then runs into its `{`. When the token standing there
is anything else php's parser stops ON it and says what it wanted. A control
structure's unbraced body takes no declaration at all, `function` there opens
only a closure, and `use` is a top-level statement; a `switch` case's
statements are a statement list, which does take a declaration. An unbraced
`do` body's own `;` is not the token after it.
--FILE--
<?php
$cases = [
    'abstract;', 'final 1;', 'readonly $x;', 'final readonly function f() {}', 'ABSTRACT',
    'readonly(1);',
    'class;', 'trait 1 {}', 'interface list {}', 'enum abstract {}', 'class int',
    'class Foo;', 'class Foo extends Bar implements A, B;', 'class Foo extends A, B {}',
    'class Foo implements A extends B {}', 'interface I extends A, B Foo', 'trait T extends A {}',
    'enum E: string implements A;', 'final class Foo extends Bar', 'class Foo extends {}',
    'class Foo implements A, {}', 'enum E: {}',
    'fn;', 'fn Foo;', 'global;', 'global 1;', 'try;', 'try $x;', 'unset;', 'unset $x;', 'use;', 'use $x;',
    'function f() { use X; }', 'if (1) { use X; }', 'namespace A { use B; }',
    'if (1) abstract;', 'if (1) class X {}', 'while (0) enum E {}', 'do trait T {} while (0);',
    'if (1) function f() {}', 'if (1) function &f() {}', 'if (1) $f = function () {};',
    'switch (1) { case 1: function f() {} }',
    'do ;', 'do f();', 'do', 'do {};',
    'f(int 1);', 'global self;',
];
foreach ($cases as $c) {
    try { eval($c); echo "compiled: $c\n"; }
    catch (ParseError $e) { echo str_pad($c, 40), $e->getMessage(), "\n"; }
    catch (Error $e) { echo str_pad($c, 40), get_class($e), ': ', $e->getMessage(), "\n"; }
}
?>
--EXPECT--
abstract;                               syntax error, unexpected token ";", expecting "abstract" or "final" or "readonly" or "class"
final 1;                                syntax error, unexpected integer "1", expecting "abstract" or "final" or "readonly" or "class"
readonly $x;                            syntax error, unexpected variable "$x", expecting "abstract" or "final" or "readonly" or "class"
final readonly function f() {}          syntax error, unexpected token "function", expecting "abstract" or "final" or "readonly" or "class"
ABSTRACT                                syntax error, unexpected end of file, expecting "abstract" or "final" or "readonly" or "class"
readonly(1);                            Error: Call to undefined function readonly()
class;                                  syntax error, unexpected token ";", expecting identifier
trait 1 {}                              syntax error, unexpected integer "1", expecting identifier
interface list {}                       syntax error, unexpected token "list", expecting identifier
enum abstract {}                        syntax error, unexpected token "abstract", expecting identifier
class int                               syntax error, unexpected end of file, expecting "{"
class Foo;                              syntax error, unexpected token ";", expecting "{"
class Foo extends Bar implements A, B;  syntax error, unexpected token ";", expecting "{"
class Foo extends A, B {}               syntax error, unexpected token ",", expecting "{"
class Foo implements A extends B {}     syntax error, unexpected token "extends", expecting "{"
interface I extends A, B Foo            syntax error, unexpected identifier "Foo", expecting "{"
trait T extends A {}                    syntax error, unexpected token "extends", expecting "{"
enum E: string implements A;            syntax error, unexpected token ";", expecting "{"
final class Foo extends Bar             syntax error, unexpected end of file, expecting "{"
class Foo extends {}                    syntax error, unexpected token "{"
class Foo implements A, {}              syntax error, unexpected token "{"
enum E: {}                              syntax error, unexpected token "{"
fn;                                     syntax error, unexpected token ";", expecting "("
fn Foo;                                 syntax error, unexpected identifier "Foo", expecting "("
global;                                 syntax error, unexpected token ";", expecting variable or "$"
global 1;                               syntax error, unexpected integer "1", expecting variable or "$"
try;                                    syntax error, unexpected token ";", expecting "{"
try $x;                                 syntax error, unexpected variable "$x", expecting "{"
unset;                                  syntax error, unexpected token ";", expecting "("
unset $x;                               syntax error, unexpected variable "$x", expecting "("
use;                                    syntax error, unexpected token ";"
use $x;                                 syntax error, unexpected variable "$x"
function f() { use X; }                 syntax error, unexpected token "use"
if (1) { use X; }                       syntax error, unexpected token "use"
compiled: namespace A { use B; }
if (1) abstract;                        syntax error, unexpected token "abstract"
if (1) class X {}                       syntax error, unexpected token "class"
while (0) enum E {}                     syntax error, unexpected token "enum"
do trait T {} while (0);                syntax error, unexpected token "trait"
if (1) function f() {}                  syntax error, unexpected identifier "f", expecting "("
if (1) function &f() {}                 syntax error, unexpected identifier "f", expecting "("
compiled: if (1) $f = function () {};
compiled: switch (1) { case 1: function f() {} }
do ;                                    syntax error, unexpected end of file, expecting "while"
do f();                                 syntax error, unexpected end of file, expecting "while"
do                                      syntax error, unexpected end of file
do {};                                  syntax error, unexpected token ";", expecting "while"
f(int 1);                               syntax error, unexpected integer "1", expecting ")"
global self;                            syntax error, unexpected identifier "self", expecting variable or "$"
