--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class constant may not narrow the one it overrides, nor override a final interface one
--FILE--
<?php
$cases = [
    'interface I { const FOO = 1; } class C implements I { private const FOO = 1; }',
    'interface I { const FOO = 1; } interface J extends I {} class C implements J { protected const FOO = 1; }',
    'interface I { const FOO = 1; } abstract class B implements I {} class C extends B { private const FOO = 1; }',
    'class P { public const FOO = 1; } class C extends P { protected const FOO = 1; }',
    'class P { protected const FOO = 1; } class C extends P { private const FOO = 1; }',
    'interface I { final const X = 1; } class C implements I { const X = 2; }',
    'interface I { const FOO = 1; } class C implements I { private const FOO = 1; } $x = ;',
    'interface I { const A = 1; } class P { protected const B = 1; } class C extends P implements I { const A = 2; public const B = 3; } echo C::A, C::B, "\n";',
];
$dir = sys_get_temp_dir() . '/phl-constvis-' . getmypid();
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
interface I { const FOO = 1; } class C implements I { private const FOO = 1; } => [Fatal error: Access level to C::FOO must be public (as in interface I) @2|Stack trace:|#0 {main}] 255
interface I { const FOO = 1; } interface J extends I {} class C implements J { protected const FOO = 1; } => [Fatal error: Access level to C::FOO must be public (as in interface I) @2|Stack trace:|#0 {main}] 255
interface I { const FOO = 1; } abstract class B implements I {} class C extends B { private const FOO = 1; } => [Fatal error: Access level to C::FOO must be public (as in interface I) @2|Stack trace:|#0 {main}] 255
class P { public const FOO = 1; } class C extends P { protected const FOO = 1; } => [Fatal error: Access level to C::FOO must be public (as in class P) @2|Stack trace:|#0 {main}] 255
class P { protected const FOO = 1; } class C extends P { private const FOO = 1; } => [Fatal error: Access level to C::FOO must be protected (as in class P) or weaker @2|Stack trace:|#0 {main}] 255
interface I { final const X = 1; } class C implements I { const X = 2; } => [Fatal error: C::X cannot override final constant I::X @2|Stack trace:|#0 {main}] 255
interface I { const FOO = 1; } class C implements I { private const FOO = 1; } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
interface I { const A = 1; } class P { protected const B = 1; } class C extends P implements I { const A = 2; public const B = 3; } echo C::A, C::B, "\n"; => [23] 0
