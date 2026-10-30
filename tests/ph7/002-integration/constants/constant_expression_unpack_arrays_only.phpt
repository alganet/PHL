--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constant expression spreads arrays only
--FILE--
<?php
$cases = [
    'const C = [...new ArrayObject([1])]; echo "not reached";',
    'const N = null; const C = [...N];',
    'enum E { case A; } const C = [...E::A];',
    'const T = new ArrayObject([1]); const C = [...T];',
    'const C = [...[1], ...(new ArrayObject([2]))];',
    'function f($a = [...new ArrayObject([1])]) {} try { f(); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }',
    '#[Attribute] class At { function __construct(public $a) {} } #[At([...new ArrayObject([1])])] class X {} try { (new ReflectionClass("X"))->getAttributes()[0]->newInstance(); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'const C = [...[1, 2], ...["a" => 3]]; echo json_encode(C), "\n";',
    'function g() { static $s = [...new ArrayObject([5])]; return $s; } echo json_encode(g()), "\n";',
    'const F = static function () { return [...new ArrayObject([1])]; }; echo json_encode((F)()), "\n";',
    'function h($a = new ArrayObject([...[1, 2]])) { return count($a); } echo h(), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-cunpack-' . getmypid();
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
const C = [...new ArrayObject([1])]; echo "not reached"; => [Fatal error: Uncaught Error: Only arrays can be unpacked in constant expression @2|Stack trace:|#0 {main}|  thrown @2] 255
const N = null; const C = [...N]; => [Fatal error: Uncaught Error: Only arrays can be unpacked in constant expression @2|Stack trace:|#0 {main}|  thrown @2] 255
enum E { case A; } const C = [...E::A]; => [Fatal error: Uncaught Error: Only arrays can be unpacked in constant expression @2|Stack trace:|#0 {main}|  thrown @2] 255
const T = new ArrayObject([1]); const C = [...T]; => [Fatal error: Uncaught Error: Only arrays can be unpacked in constant expression @2|Stack trace:|#0 {main}|  thrown @2] 255
const C = [...[1], ...(new ArrayObject([2]))]; => [Fatal error: Uncaught Error: Only arrays can be unpacked in constant expression @2|Stack trace:|#0 {main}|  thrown @2] 255
function f($a = [...new ArrayObject([1])]) {} try { f(); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } => [Error: Only arrays can be unpacked in constant expression] 0
#[Attribute] class At { function __construct(public $a) {} } #[At([...new ArrayObject([1])])] class X {} try { (new ReflectionClass("X"))->getAttributes()[0]->newInstance(); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [Only arrays can be unpacked in constant expression] 0
const C = [...[1, 2], ...["a" => 3]]; echo json_encode(C), "\n"; => [{"0":1,"1":2,"a":3}] 0
function g() { static $s = [...new ArrayObject([5])]; return $s; } echo json_encode(g()), "\n"; => [[5]] 0
const F = static function () { return [...new ArrayObject([1])]; }; echo json_encode((F)()), "\n"; => [[1]] 0
function h($a = new ArrayObject([...[1, 2]])) { return count($a); } echo h(), "\n"; => [2] 0
