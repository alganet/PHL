--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constant inherited from two declarations neither overrides is ambiguous
--FILE--
<?php
$cases = [
    'interface I1 { const C = 1; } interface I2 { const C = 2; } class C implements I1, I2 {}',
    'interface I1 { const C = 1; } interface I2 { const C = 2; } interface I3 extends I1, I2 {}',
    'interface I { const C = 1; } class P { const C = 2; } class C2 extends P implements I {}',
    'interface A { const FOO = 1; } interface B { const FOO = 2; } enum Foo implements A, B {}',
    'interface I1 { const C = 1; } interface I2 { const C = 2; } class C implements I1, I2 {} $x = ;',
    'interface I { const C = 1; } interface J extends I {} class P implements I {} class C extends P implements I, J {} interface K { const C = 1; } class D implements K { const C = 3; } echo C::C, D::C, "\n";',
];
$dir = sys_get_temp_dir() . '/phl-constamb-' . getmypid();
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
interface I1 { const C = 1; } interface I2 { const C = 2; } class C implements I1, I2 {} => [Fatal error: Class C inherits both I1::C and I2::C, which is ambiguous @2|Stack trace:|#0 {main}] 255
interface I1 { const C = 1; } interface I2 { const C = 2; } interface I3 extends I1, I2 {} => [Fatal error: Interface I3 inherits both I1::C and I2::C, which is ambiguous @2|Stack trace:|#0 {main}] 255
interface I { const C = 1; } class P { const C = 2; } class C2 extends P implements I {} => [Fatal error: Class C2 inherits both P::C and I::C, which is ambiguous @2|Stack trace:|#0 {main}] 255
interface A { const FOO = 1; } interface B { const FOO = 2; } enum Foo implements A, B {} => [Fatal error: Enum Foo inherits both A::FOO and B::FOO, which is ambiguous @2|Stack trace:|#0 {main}] 255
interface I1 { const C = 1; } interface I2 { const C = 2; } class C implements I1, I2 {} $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
interface I { const C = 1; } interface J extends I {} class P implements I {} class C extends P implements I, J {} interface K { const C = 1; } class D implements K { const C = 3; } echo C::C, D::C, "\n"; => [13] 0
