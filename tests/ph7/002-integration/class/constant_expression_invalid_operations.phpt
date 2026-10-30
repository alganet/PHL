--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An operator or a construct with no constant-expression form is refused in a constant, a default or an enum case
--FILE--
<?php
$cases = [
    'class C { const X = @1; }',
    'class C { public $p = print 1; }',
    'function f($a = clone A) { }',
    'const Y = 1 instanceof A;',
    'enum E: int { case A = match(1) { 1 => 2 }; }',
    'class C { const X = isset(A); }',
    'class C { const X = throw new E; }',
    'class C { const X = A::print; } echo "ok\n";',
];
$dir = sys_get_temp_dir() . '/phl-constops-' . getmypid();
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
class C { const X = @1; } => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
class C { public $p = print 1; } => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
function f($a = clone A) { } => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
const Y = 1 instanceof A; => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
enum E: int { case A = match(1) { 1 => 2 }; } => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
class C { const X = isset(A); } => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
class C { const X = throw new E; } => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
class C { const X = A::print; } echo "ok\n"; => [ok] 0
