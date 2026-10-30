--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference method is "& C::m()" in a declaration-compatibility error
--FILE--
<?php
$cases = [
    'class B { function &t($a) {} } class S extends B { function &t() {} }',
    'class B { function t($a) {} } class S extends B { function &t() {} }',
    'interface I { function &t(int $a): array; } class S implements I { function &t() {} }',
    'abstract class B { abstract function &t($a); } class S extends B { function &t(): int {} }',
    'class B { function &t(): int {} } class S extends B { function &t(): string {} }',
];
$dir = sys_get_temp_dir() . '/phl-refretm-' . getmypid();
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
class B { function &t($a) {} } class S extends B { function &t() {} } => [Fatal error: Declaration of & S::t() must be compatible with & B::t($a) @2|Stack trace:|#0 {main}] 255
class B { function t($a) {} } class S extends B { function &t() {} } => [Fatal error: Declaration of & S::t() must be compatible with B::t($a) @2|Stack trace:|#0 {main}] 255
interface I { function &t(int $a): array; } class S implements I { function &t() {} } => [Fatal error: Declaration of & S::t() must be compatible with & I::t(int $a): array @2|Stack trace:|#0 {main}] 255
abstract class B { abstract function &t($a); } class S extends B { function &t(): int {} } => [Fatal error: Declaration of & S::t(): int must be compatible with & B::t($a) @2|Stack trace:|#0 {main}] 255
class B { function &t(): int {} } class S extends B { function &t(): string {} } => [Fatal error: Declaration of & S::t(): string must be compatible with & B::t(): int @2|Stack trace:|#0 {main}] 255
