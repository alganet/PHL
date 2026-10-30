--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class constant overriding a typed one keeps a type under it
--FILE--
<?php
$cases = [
    'class A { public const int C = 1; } class B extends A { public const string C = "a"; }',
    'class A { public const int C = 1; } class B extends A { public const C = 0; }',
    'interface A { public const string C = "A"; } class B implements A { public const C = "B"; }',
    'class A { const int C = 1; } class B extends A { const int|string C = 2; }',
    'class A1 { const ?B1 C = null; } class A2 extends A1 { const ?B2 C = null; }',
    'class A { const int C = 1; } class B extends A { const string C = "x"; } $x = ;',
    'class A1 { const ?B1 C = null; } class A2 extends A1 { const ?B2 C = null; } class B1 {} class B2 extends B1 {} class P { const int|string K = 1; } class Q extends P { const int K = 2; } class R { const K = 1; } class S extends R { const int K = 3; } echo Q::K, S::K, "\n";',
];
$dir = sys_get_temp_dir() . '/phl-consttype-' . getmypid();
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
class A { public const int C = 1; } class B extends A { public const string C = "a"; } => [Fatal error: Type of B::C must be compatible with A::C of type int @2|Stack trace:|#0 {main}] 255
class A { public const int C = 1; } class B extends A { public const C = 0; } => [Fatal error: Type of B::C must be compatible with A::C of type int @2|Stack trace:|#0 {main}] 255
interface A { public const string C = "A"; } class B implements A { public const C = "B"; } => [Fatal error: Type of B::C must be compatible with A::C of type string @2|Stack trace:|#0 {main}] 255
class A { const int C = 1; } class B extends A { const int|string C = 2; } => [Fatal error: Type of B::C must be compatible with A::C of type int @2|Stack trace:|#0 {main}] 255
class A1 { const ?B1 C = null; } class A2 extends A1 { const ?B2 C = null; } => [Fatal error: Type of A2::C must be compatible with A1::C of type ?B1 @2|Stack trace:|#0 {main}] 255
class A { const int C = 1; } class B extends A { const string C = "x"; } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
class A1 { const ?B1 C = null; } class A2 extends A1 { const ?B2 C = null; } class B1 {} class B2 extends B1 {} class P { const int|string K = 1; } class Q extends P { const int K = 2; } class R { const K = 1; } class S extends R { const int K = 3; } echo Q::K, S::K, "\n"; => [23] 0
