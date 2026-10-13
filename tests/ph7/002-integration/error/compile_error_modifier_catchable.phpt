--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A modifier rule refused in eval() or an include is a catchable CompileError, not the end of the script
--FILE--
<?php
$codes = [
    'class A { public public $x; }',
    'class A { abstract final function f(); }',
    'final abstract class B {}',
    'final final class C {}',
    'class A { static static function f() {} }',
    'class A { readonly readonly int $x; }',
    'abstract class A { abstract abstract function f(); }',
    'class A { abstract const X = 1; }',
    'class A { readonly function f() {} }',
    'class A { function __construct(static $x) {} }',
    'class A { function __construct(public public $x) {} }',
    'class A { public $x { final final get => 1; } }',
    'class A { public $x { static get => 1; } }',
    'abstract class A { final abstract public $x { get; } }',
    'function f() { __halt_compiler(); }',
    '$x = ;',
];
foreach ($codes as $code) {
    try {
        eval($code);
    } catch (CompileError $e) {
        echo get_class($e), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$f = tempnam(sys_get_temp_dir(), 'phl');
file_put_contents($f, "<?php\n\nclass D { private protected \$p; }\n");
try {
    include $f;
} catch (CompileError $e) {
    echo get_class($e), ": ", $e->getMessage(), " @", $e->getLine(), " ", $e->getFile() === $f ? "in the file" : "elsewhere", "\n";
}
unlink($f);
echo "after\n";
?>
--EXPECT--
CompileError: Multiple access type modifiers are not allowed @1
CompileError: Cannot use the final modifier on an abstract method @1
CompileError: Cannot use the final modifier on an abstract class @1
CompileError: Multiple final modifiers are not allowed @1
CompileError: Multiple static modifiers are not allowed @1
CompileError: Multiple readonly modifiers are not allowed @1
CompileError: Multiple abstract modifiers are not allowed @1
CompileError: Cannot use the abstract modifier on a class constant @1
CompileError: Cannot use the readonly modifier on a method @1
CompileError: Cannot use the static modifier on a parameter @1
CompileError: Multiple access type modifiers are not allowed @1
CompileError: Multiple final modifiers are not allowed @1
CompileError: Cannot use the static modifier on a property hook @1
CompileError: Cannot use the final modifier on an abstract property @1
CompileError: __HALT_COMPILER() can only be used from the outermost scope @1
ParseError: syntax error, unexpected token ";" @1
CompileError: Multiple access type modifiers are not allowed @3 in the file
after
