--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An instance method call, first-class callable included, is no constant operation
--FILE--
<?php
$cases = [
    'class Foo { function m() {} } const C = (new Foo)->m(...);',
    'class Foo { function m() {} } const C = (new Foo)?->m(...);',
    'class Foo { function m() {} } const C = (new Foo)->{"m"}(...);',
    'class Foo { function m() {} } class B { const C = (new Foo)->m(...); }',
    'class Foo { function m() {} } class B { const C = new Foo()->m(); }',
    'class Foo { function m() {} } class B { const C = [new Foo, (new Foo)->m(...)]; }',
    'class Foo { function m() {} } function f($a = (new Foo)->m()) {}',
    'enum E: string { case A = "a"; } class B { const C = E::A->value; } var_dump(B::C);',
    'const C = strlen(...); var_dump(C instanceof Closure);',
];
$dir = sys_get_temp_dir() . '/phl-inst-call-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
class Foo { function m() {} } const C = (new Foo)->m(...); => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
class Foo { function m() {} } const C = (new Foo)?->m(...); => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
class Foo { function m() {} } const C = (new Foo)->{"m"}(...); => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
class Foo { function m() {} } class B { const C = (new Foo)->m(...); } => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
class Foo { function m() {} } class B { const C = new Foo()->m(); } => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
class Foo { function m() {} } class B { const C = [new Foo, (new Foo)->m(...)]; } => [Fatal error: New expressions are not supported in this context @2|Stack trace:|#0 {main}] 255
class Foo { function m() {} } function f($a = (new Foo)->m()) {} => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
enum E: string { case A = "a"; } class B { const C = E::A->value; } var_dump(B::C); => [string(1) "a"] 0
const C = strlen(...); var_dump(C instanceof Closure); => [bool(true)] 0
