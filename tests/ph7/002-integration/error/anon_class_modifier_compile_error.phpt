--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An anonymous class's abstract, final or second readonly modifier is a CompileError on that modifier's line
--FILE--
<?php
$codes = [
    'new final class {};',
    'new abstract class {};',
    "new readonly\nreadonly class {};",
    "new readonly\n\nfinal class {};",
    "new abstract\nfinal class {};",
    'new final x;',
    'new #[A] final class {};',
    'new final class { $x = ; };',
    'new readonly x;',
];
foreach ($codes as $code) {
    try {
        eval($code);
    } catch (CompileError $e) {
        echo get_class($e), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$f = sys_get_temp_dir() . '/anon_class_modifier_' . getmypid() . '.php';
file_put_contents($f, "<?php\n\nnew final class {};\n");
try {
    include $f;
} catch (CompileError $e) {
    echo get_class($e), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
}
unlink($f);
$o = new readonly class(1) { public function __construct(public int $a) {} };
echo $o->a, "\n";
?>
--EXPECT--
CompileError: Cannot use the final modifier on an anonymous class @1
CompileError: Cannot use the abstract modifier on an anonymous class @1
CompileError: Multiple readonly modifiers are not allowed @2
CompileError: Cannot use the final modifier on an anonymous class @3
CompileError: Cannot use the abstract modifier on an anonymous class @1
CompileError: Cannot use the final modifier on an anonymous class @1
CompileError: Cannot use the final modifier on an anonymous class @1
CompileError: Cannot use the final modifier on an anonymous class @1
ParseError: syntax error, unexpected identifier "x", expecting "class" @1
CompileError: Cannot use the final modifier on an anonymous class @3
1
