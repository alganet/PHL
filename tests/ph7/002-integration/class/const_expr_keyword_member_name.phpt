--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class constant named yield, fn or function can be read in a constant expression
--FILE--
<?php
class C {
    const yield = 1;
    const fn = 2;
    const function = 3;
    const A = self::yield + self::fn + C::function;
    const B = [self::yield, self::fn];
}
echo C::A, " ", json_encode(C::B), "\n";
enum E: int {
    case yield = 1;
    const F = self::yield;
}
var_dump(E::F);
function f($x = C::fn) { return $x; }
echo f(), "\n";
$cases = [
    'class D { const X = yield 1; }',
    'class D { const X = fn() => 1; }',
    'class D { const X = function () {}; }',
];
$dir = sys_get_temp_dir() . '/phl-constkwmember-' . getmypid();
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
6 [1,2]
enum(E::yield)
2
class D { const X = yield 1; } => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
class D { const X = fn() => 1; } => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
class D { const X = function () {}; } => [Fatal error: Closures in constant expressions must be static @2|Stack trace:|#0 {main}] 255
