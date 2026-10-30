--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An interface extending several judges a method one parent gave against the next parent's
--FILE--
<?php
$cases = [
    'interface D { static function B(); } interface C { function b(); } interface A extends D, C {} echo "not reached";',
    'interface C { function b(); } interface D { static function B(); } interface A extends C, D {}',
    'interface D { function m(int $x); } interface C { function m(string $x); } interface A extends D, C {}',
    'interface D { function m(): ?int; } interface C { function m(): int; } interface A extends D, C {}',
    'interface D { function m(): int; } interface C { function m(): ?int; } interface A extends D, C {} echo "narrower first is fine\n";',
    'interface D { function m(); } interface C extends D {} interface A extends D, C {} echo "one method through two parents\n";',
    'interface D { function m(): ?int; } interface C { function m(): int; } interface A extends D, C { function m(): int; } echo "an own declaration settles it\n";',
];
$dir = sys_get_temp_dir() . '/phl-ifacemeth-' . getmypid();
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
interface D { static function B(); } interface C { function b(); } interface A extends D, C {} echo "not reached"; => [Fatal error: Cannot make non static method C::B() static in class D @2|Stack trace:|#0 {main}] 255
interface C { function b(); } interface D { static function B(); } interface A extends C, D {} => [Fatal error: Cannot make static method D::b() non static in class C @2|Stack trace:|#0 {main}] 255
interface D { function m(int $x); } interface C { function m(string $x); } interface A extends D, C {} => [Fatal error: Declaration of D::m(int $x) must be compatible with C::m(string $x) @2|Stack trace:|#0 {main}] 255
interface D { function m(): ?int; } interface C { function m(): int; } interface A extends D, C {} => [Fatal error: Declaration of D::m(): ?int must be compatible with C::m(): int @2|Stack trace:|#0 {main}] 255
interface D { function m(): int; } interface C { function m(): ?int; } interface A extends D, C {} echo "narrower first is fine\n"; => [narrower first is fine] 0
interface D { function m(); } interface C extends D {} interface A extends D, C {} echo "one method through two parents\n"; => [one method through two parents] 0
interface D { function m(): ?int; } interface C { function m(): int; } interface A extends D, C { function m(): int; } echo "an own declaration settles it\n"; => [an own declaration settles it] 0
