--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class constant or ::class as a destructuring target is php's compile fatal "Assignments can only happen to writable values"
--FILE--
<?php
$cases = [
    '[$a::class, $b] = [1, 2]; echo "ran\n";',
    'list($a, $b::class) = [1, 2];',
    'foreach ([[1]] as [$a::class]) {}',
    '[[$a::class]] = [[1]];',
    '[C::A] = [1];',
    '["k" => C::class] = ["k" => 1];',
    '[static::A] = [1];',
    '[C::{"x"}] = [1];',
    'class C { static $s; } [C::$s, $b] = [1, 2]; var_dump(C::$s, $b);',
];
$dir = sys_get_temp_dir() . '/phl-listclassconst-' . getmypid();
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
[$a::class, $b] = [1, 2]; echo "ran\n"; => [Fatal error: Assignments can only happen to writable values @2|Stack trace:|#0 {main}] 255
list($a, $b::class) = [1, 2]; => [Fatal error: Assignments can only happen to writable values @2|Stack trace:|#0 {main}] 255
foreach ([[1]] as [$a::class]) {} => [Fatal error: Assignments can only happen to writable values @2|Stack trace:|#0 {main}] 255
[[$a::class]] = [[1]]; => [Fatal error: Assignments can only happen to writable values @2|Stack trace:|#0 {main}] 255
[C::A] = [1]; => [Fatal error: Assignments can only happen to writable values @2|Stack trace:|#0 {main}] 255
["k" => C::class] = ["k" => 1]; => [Fatal error: Assignments can only happen to writable values @2|Stack trace:|#0 {main}] 255
[static::A] = [1]; => [Fatal error: Assignments can only happen to writable values @2|Stack trace:|#0 {main}] 255
[C::{"x"}] = [1]; => [Fatal error: Assignments can only happen to writable values @2|Stack trace:|#0 {main}] 255
class C { static $s; } [C::$s, $b] = [1, 2]; var_dump(C::$s, $b); => [int(1)|int(2)] 0
