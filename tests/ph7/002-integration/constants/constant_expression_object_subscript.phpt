--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constant expression subscripts no object
--FILE--
<?php
$cases = [
    'enum Foo implements ArrayAccess { case Bar; public function offsetGet($k): mixed { return 42; } public function offsetExists($k): bool { return true; } public function offsetSet($k, $v): void {} public function offsetUnset($k): void {} } class X { const C = Foo::Bar[0]; } var_dump(X::C);',
    'const A = new ArrayObject([1]); const B = A[0];',
    'function f($a = (new ArrayObject([1]))[0]) {} try { f(); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }',
    'class X { const C = [1, 2][1]; const D = "ab"[0]; } var_dump(X::C, X::D);',
    'const L = [[1]]; const M = L[0][0]; var_dump(M);',
    'function g() { static $s = (new ArrayObject([4]))[0]; return $s; } var_dump(g());',
    'const F = static function () { return (new ArrayObject([3]))[0]; }; var_dump((F)());',
];
$dir = sys_get_temp_dir() . '/phl-cdim-' . getmypid();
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
enum Foo implements ArrayAccess { case Bar; public function offsetGet($k): mixed { return 42; } public function offsetExists($k): bool { return true; } public function offsetSet($k, $v): void {} public function offsetUnset($k): void {} } class X { const C = Foo::Bar[0]; } var_dump(X::C); => [Fatal error: Uncaught Error: Cannot use [] on objects in constant expression @2|Stack trace:|#0 {main}|  thrown @2] 255
const A = new ArrayObject([1]); const B = A[0]; => [Fatal error: Uncaught Error: Cannot use [] on objects in constant expression @2|Stack trace:|#0 {main}|  thrown @2] 255
function f($a = (new ArrayObject([1]))[0]) {} try { f(); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } => [Error: Cannot use [] on objects in constant expression] 0
class X { const C = [1, 2][1]; const D = "ab"[0]; } var_dump(X::C, X::D); => [int(2)|string(1) "a"] 0
const L = [[1]]; const M = L[0][0]; var_dump(M); => [int(1)] 0
function g() { static $s = (new ArrayObject([4]))[0]; return $s; } var_dump(g()); => [int(4)] 0
const F = static function () { return (new ArrayObject([3]))[0]; }; var_dump((F)()); => [int(3)] 0
