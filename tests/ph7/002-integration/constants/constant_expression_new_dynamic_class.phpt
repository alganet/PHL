--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A new in a constant expression names its class at compile time
--FILE--
<?php
$cases = [
    'echo "compiled\n"; function f($a = new $b) {}',
    'echo "compiled\n"; function f($a = new $b->c) {}',
    'echo "compiled\n"; function f($a = new ($b)) {}',
    'echo "compiled\n"; function f($a = new ($b . "x")) {}',
    'echo "compiled\n"; function f($a = new (strlen("a"))) {}',
    'echo "compiled\n"; class C { function f($a = new (static::X)) {} }',
    'echo "compiled\n"; #[A(new $x)] function f() {}',
    'echo "compiled\n"; function f($a = new static) {}',
    'echo "compiled\n"; class C { function f($a = new static()) {} }',
    'echo "compiled\n"; const X = new static;',
    'const X = new ("stdClass"); echo get_class(X), "\n";',
    'const X = new (stdClass::class); echo get_class(X), "\n";',
    'class C { function f($a = new self) { return get_class($a); } } echo (new C)->f(), "\n";',
    'function f($a = new ArrayObject([$b ?? 1])) {} echo "compiled\n";',
];
$dir = sys_get_temp_dir() . '/phl-newdyn-' . getmypid();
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
echo "compiled\n"; function f($a = new $b) {} => [Fatal error: Cannot use dynamic class name in constant expression @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; function f($a = new $b->c) {} => [Fatal error: Cannot use dynamic class name in constant expression @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; function f($a = new ($b)) {} => [Fatal error: Cannot use dynamic class name in constant expression @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; function f($a = new ($b . "x")) {} => [Fatal error: Cannot use dynamic class name in constant expression @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; function f($a = new (strlen("a"))) {} => [Fatal error: Cannot use dynamic class name in constant expression @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; class C { function f($a = new (static::X)) {} } => [Fatal error: Cannot use dynamic class name in constant expression @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; #[A(new $x)] function f() {} => [Fatal error: Cannot use dynamic class name in constant expression @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; function f($a = new static) {} => [Fatal error: "static" is not allowed in compile-time constants @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; class C { function f($a = new static()) {} } => [Fatal error: "static" is not allowed in compile-time constants @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; const X = new static; => [Fatal error: "static" is not allowed in compile-time constants @2|Stack trace:|#0 {main}] 255
const X = new ("stdClass"); echo get_class(X), "\n"; => [stdClass] 0
const X = new (stdClass::class); echo get_class(X), "\n"; => [stdClass] 0
class C { function f($a = new self) { return get_class($a); } } echo (new C)->f(), "\n"; => [C] 0
function f($a = new ArrayObject([$b ?? 1])) {} echo "compiled\n"; => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
