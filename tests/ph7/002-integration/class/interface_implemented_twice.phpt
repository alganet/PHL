--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An interface implemented twice, or BackedEnum by a pure enum, is refused
--FILE--
<?php
$cases = [
    'interface A {} class C implements A, \\A {}',
    'interface A {} interface X {} interface B extends A, X, X {}',
    'interface A {} enum E implements A, A {}',
    'enum E: int implements UnitEnum { case A = 1; }',
    'interface I extends BackedEnum {} enum E implements I { case A; }',
    'interface A {} class C implements A, A {} $x = ;',
    'interface A {} class P implements A {} class C extends P implements A {} echo "ran\n";',
];
$dir = sys_get_temp_dir() . '/phl-ifacetwice-' . getmypid();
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
interface A {} class C implements A, \A {} => [Fatal error: Class C cannot implement previously implemented interface A @2|Stack trace:|#0 {main}] 255
interface A {} interface X {} interface B extends A, X, X {} => [Fatal error: Interface B cannot implement previously implemented interface X @2|Stack trace:|#0 {main}] 255
interface A {} enum E implements A, A {} => [Fatal error: Enum E cannot implement previously implemented interface A @2|Stack trace:|#0 {main}] 255
enum E: int implements UnitEnum { case A = 1; } => [Fatal error: Enum E cannot implement previously implemented interface UnitEnum @2|Stack trace:|#0 {main}] 255
interface I extends BackedEnum {} enum E implements I { case A; } => [Fatal error: Non-backed enum E cannot implement interface BackedEnum @2|Stack trace:|#0 {main}] 255
interface A {} class C implements A, A {} $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
interface A {} class P implements A {} class C extends P implements A {} echo "ran\n"; => [ran] 0
