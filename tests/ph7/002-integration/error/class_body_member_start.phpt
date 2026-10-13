--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class-body member php's grammar cannot start is a parse error expecting "function", or "variable" after modifiers
--FILE--
<?php
$members = [
    'int $x;',
    '$x = 1;',
    '?int $x;',
    '\Foo $x;',
    'Foo\Bar $x;',
    '(A&B)|null $x;',
    'mixed $x { get; }',
    'foo();',
    'public;',
    'public foo;',
    'public 1;',
    'public ?;',
    'public int|;',
    'public callable;',
    'public case A;',
    'public \Foo;',
    'abstract final 1;',
    'static static foo;',
    'public(set) public(set);',
];
foreach (['class', 'interface', 'trait', 'enum'] as $kind) {
    foreach ($members as $m) {
        try {
            eval("$kind A {\n$m\n}");
            echo "compiled\n";
        } catch (CompileError $e) {
            echo $kind, ' { ', $m, ' } ', get_class($e), ': ', $e->getMessage(), ' @', $e->getLine(), "\n";
        }
    }
}
?>
--EXPECT--
class { int $x; } ParseError: syntax error, unexpected identifier "int", expecting "function" @2
class { $x = 1; } ParseError: syntax error, unexpected variable "$x", expecting "function" @2
class { ?int $x; } ParseError: syntax error, unexpected token "?", expecting "function" @2
class { \Foo $x; } ParseError: syntax error, unexpected fully qualified name "\Foo", expecting "function" @2
class { Foo\Bar $x; } ParseError: syntax error, unexpected namespaced name "Foo\Bar", expecting "function" @2
class { (A&B)|null $x; } ParseError: syntax error, unexpected token "(", expecting "function" @2
class { mixed $x { get; } } ParseError: syntax error, unexpected identifier "mixed", expecting "function" @2
class { foo(); } ParseError: syntax error, unexpected identifier "foo", expecting "function" @2
class { public; } ParseError: syntax error, unexpected token ";", expecting variable @2
class { public foo; } ParseError: syntax error, unexpected token ";", expecting variable @2
class { public 1; } ParseError: syntax error, unexpected integer "1", expecting variable @2
class { public ?; } ParseError: syntax error, unexpected token ";" @2
class { public int|; } ParseError: syntax error, unexpected token ";" @2
class { public callable; } ParseError: syntax error, unexpected token ";", expecting variable @2
class { public case A; } ParseError: syntax error, unexpected token "case", expecting variable @2
class { public \Foo; } ParseError: syntax error, unexpected token ";", expecting variable @2
class { abstract final 1; } CompileError: Cannot use the final modifier on an abstract property @2
class { static static foo; } CompileError: Multiple static modifiers are not allowed @2
class { public(set) public(set); } CompileError: Multiple access type modifiers are not allowed @2
interface { int $x; } ParseError: syntax error, unexpected identifier "int", expecting "function" @2
interface { $x = 1; } ParseError: syntax error, unexpected variable "$x", expecting "function" @2
interface { ?int $x; } ParseError: syntax error, unexpected token "?", expecting "function" @2
interface { \Foo $x; } ParseError: syntax error, unexpected fully qualified name "\Foo", expecting "function" @2
interface { Foo\Bar $x; } ParseError: syntax error, unexpected namespaced name "Foo\Bar", expecting "function" @2
interface { (A&B)|null $x; } ParseError: syntax error, unexpected token "(", expecting "function" @2
interface { mixed $x { get; } } ParseError: syntax error, unexpected identifier "mixed", expecting "function" @2
interface { foo(); } ParseError: syntax error, unexpected identifier "foo", expecting "function" @2
interface { public; } ParseError: syntax error, unexpected token ";", expecting variable @2
interface { public foo; } ParseError: syntax error, unexpected token ";", expecting variable @2
interface { public 1; } ParseError: syntax error, unexpected integer "1", expecting variable @2
interface { public ?; } ParseError: syntax error, unexpected token ";" @2
interface { public int|; } ParseError: syntax error, unexpected token ";" @2
interface { public callable; } ParseError: syntax error, unexpected token ";", expecting variable @2
interface { public case A; } ParseError: syntax error, unexpected token "case", expecting variable @2
interface { public \Foo; } ParseError: syntax error, unexpected token ";", expecting variable @2
interface { abstract final 1; } CompileError: Cannot use the final modifier on an abstract property @2
interface { static static foo; } CompileError: Multiple static modifiers are not allowed @2
interface { public(set) public(set); } CompileError: Multiple access type modifiers are not allowed @2
trait { int $x; } ParseError: syntax error, unexpected identifier "int", expecting "function" @2
trait { $x = 1; } ParseError: syntax error, unexpected variable "$x", expecting "function" @2
trait { ?int $x; } ParseError: syntax error, unexpected token "?", expecting "function" @2
trait { \Foo $x; } ParseError: syntax error, unexpected fully qualified name "\Foo", expecting "function" @2
trait { Foo\Bar $x; } ParseError: syntax error, unexpected namespaced name "Foo\Bar", expecting "function" @2
trait { (A&B)|null $x; } ParseError: syntax error, unexpected token "(", expecting "function" @2
trait { mixed $x { get; } } ParseError: syntax error, unexpected identifier "mixed", expecting "function" @2
trait { foo(); } ParseError: syntax error, unexpected identifier "foo", expecting "function" @2
trait { public; } ParseError: syntax error, unexpected token ";", expecting variable @2
trait { public foo; } ParseError: syntax error, unexpected token ";", expecting variable @2
trait { public 1; } ParseError: syntax error, unexpected integer "1", expecting variable @2
trait { public ?; } ParseError: syntax error, unexpected token ";" @2
trait { public int|; } ParseError: syntax error, unexpected token ";" @2
trait { public callable; } ParseError: syntax error, unexpected token ";", expecting variable @2
trait { public case A; } ParseError: syntax error, unexpected token "case", expecting variable @2
trait { public \Foo; } ParseError: syntax error, unexpected token ";", expecting variable @2
trait { abstract final 1; } CompileError: Cannot use the final modifier on an abstract property @2
trait { static static foo; } CompileError: Multiple static modifiers are not allowed @2
trait { public(set) public(set); } CompileError: Multiple access type modifiers are not allowed @2
enum { int $x; } ParseError: syntax error, unexpected identifier "int", expecting "function" @2
enum { $x = 1; } ParseError: syntax error, unexpected variable "$x", expecting "function" @2
enum { ?int $x; } ParseError: syntax error, unexpected token "?", expecting "function" @2
enum { \Foo $x; } ParseError: syntax error, unexpected fully qualified name "\Foo", expecting "function" @2
enum { Foo\Bar $x; } ParseError: syntax error, unexpected namespaced name "Foo\Bar", expecting "function" @2
enum { (A&B)|null $x; } ParseError: syntax error, unexpected token "(", expecting "function" @2
enum { mixed $x { get; } } ParseError: syntax error, unexpected identifier "mixed", expecting "function" @2
enum { foo(); } ParseError: syntax error, unexpected identifier "foo", expecting "function" @2
enum { public; } ParseError: syntax error, unexpected token ";", expecting variable @2
enum { public foo; } ParseError: syntax error, unexpected token ";", expecting variable @2
enum { public 1; } ParseError: syntax error, unexpected integer "1", expecting variable @2
enum { public ?; } ParseError: syntax error, unexpected token ";" @2
enum { public int|; } ParseError: syntax error, unexpected token ";" @2
enum { public callable; } ParseError: syntax error, unexpected token ";", expecting variable @2
enum { public case A; } ParseError: syntax error, unexpected token "case", expecting variable @2
enum { public \Foo; } ParseError: syntax error, unexpected token ";", expecting variable @2
enum { abstract final 1; } CompileError: Cannot use the final modifier on an abstract property @2
enum { static static foo; } CompileError: Multiple static modifiers are not allowed @2
enum { public(set) public(set); } CompileError: Multiple access type modifiers are not allowed @2
