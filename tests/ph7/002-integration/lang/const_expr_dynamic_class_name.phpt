--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
::class on anything but a bare class name in a constant expression is php's compile fatal
--FILE--
<?php
$cases = [
    'class C { const A = 1; const B = self::A::class; } echo "ran\n";',
    'enum E { case A; const C = self::A::class; }',
    'const X = C::class::class;',
    'const X = (C)::class;',
    'const X = $o::class;',
    'const X = f()::class;',
    'const X = $o->p::class;',
    'const X = C::A[0]::class;',
    'function f($a = C::A::class) {}',
    'class C { public $p = self::A::class; }',
    '#[A(self::A::class)] function f() {}',
    'const X = [$v, C::A::class];',
    'const X = [new C, C::A::class];',
    'function f() { static $s = C::A::class; } echo "ran\n";',
    'namespace N; class C { const A = [self::class, \N\C::class, namespace\C::class]; } var_dump(C::A);',
];
$dir = sys_get_temp_dir() . '/phl-dynclassname-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
class C { const A = 1; const B = self::A::class; } echo "ran\n"; => [Fatal error: (expression)::class cannot be used in constant expressions @2|Stack trace:|#0 {main}] 255
enum E { case A; const C = self::A::class; } => [Fatal error: (expression)::class cannot be used in constant expressions @2|Stack trace:|#0 {main}] 255
const X = C::class::class; => [Fatal error: (expression)::class cannot be used in constant expressions @2|Stack trace:|#0 {main}] 255
const X = (C)::class; => [Fatal error: (expression)::class cannot be used in constant expressions @2|Stack trace:|#0 {main}] 255
const X = $o::class; => [Fatal error: (expression)::class cannot be used in constant expressions @2|Stack trace:|#0 {main}] 255
const X = f()::class; => [Fatal error: (expression)::class cannot be used in constant expressions @2|Stack trace:|#0 {main}] 255
const X = $o->p::class; => [Fatal error: (expression)::class cannot be used in constant expressions @2|Stack trace:|#0 {main}] 255
const X = C::A[0]::class; => [Fatal error: (expression)::class cannot be used in constant expressions @2|Stack trace:|#0 {main}] 255
function f($a = C::A::class) {} => [Fatal error: (expression)::class cannot be used in constant expressions @2|Stack trace:|#0 {main}] 255
class C { public $p = self::A::class; } => [Fatal error: (expression)::class cannot be used in constant expressions @2|Stack trace:|#0 {main}] 255
#[A(self::A::class)] function f() {} => [Fatal error: (expression)::class cannot be used in constant expressions @2|Stack trace:|#0 {main}] 255
const X = [$v, C::A::class]; => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
const X = [new C, C::A::class]; => [Fatal error: (expression)::class cannot be used in constant expressions @2|Stack trace:|#0 {main}] 255
function f() { static $s = C::A::class; } echo "ran\n"; => [ran] 0
namespace N; class C { const A = [self::class, \N\C::class, namespace\C::class]; } var_dump(C::A); => [array(3) {|  [0]=>|  string(3) "N\C"|  [1]=>|  string(3) "N\C"|  [2]=>|  string(3) "N\C"|}] 0
