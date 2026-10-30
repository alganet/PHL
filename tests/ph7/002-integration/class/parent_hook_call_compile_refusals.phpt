--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parent property hook call needs a class and no closure
--FILE--
<?php
$cases = [
    'echo "compiled\n"; var_dump(parent::$prop::get());',
    'echo "compiled\n"; $f = fn() => parent::$q::set(1);',
    'echo "compiled\n"; var_dump(PARENT::$prop::GET());',
    'echo "compiled\n"; class P { public $p; } class C extends P { public $p { get { return parent::$p::get(...); } } }',
    'echo "compiled\n"; class P { public $p; } class C extends P { public $p { set => parent::$p::set(...); } }',
    'class P { public $p = 1; } class C extends P { public $p { get => parent::$p::get() + 1; } } var_dump((new C)->p);',
    'echo "compiled\n"; var_dump(parent::$prop::other());',
];
$dir = sys_get_temp_dir() . '/phl-hookcall-' . getmypid();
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
echo "compiled\n"; var_dump(parent::$prop::get()); => [Fatal error: Cannot use "parent" when no class scope is active @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; $f = fn() => parent::$q::set(1); => [Fatal error: Cannot use "parent" when no class scope is active @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; var_dump(PARENT::$prop::GET()); => [Fatal error: Cannot use "parent" when no class scope is active @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; class P { public $p; } class C extends P { public $p { get { return parent::$p::get(...); } } } => [Fatal error: Cannot create Closure for parent property hook call @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; class P { public $p; } class C extends P { public $p { set => parent::$p::set(...); } } => [Fatal error: Cannot create Closure for parent property hook call @2|Stack trace:|#0 {main}] 255
class P { public $p = 1; } class C extends P { public $p { get => parent::$p::get() + 1; } } var_dump((new C)->p); => [int(1)] 0
echo "compiled\n"; var_dump(parent::$prop::other()); => [compiled|Fatal error: Uncaught Error: Cannot access "parent" when no class scope is active @2|Stack trace:|#0 {main}|  thrown @2] 255
