--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
parent::class in a constant expression of a class with no parent is a compile fatal
--FILE--
<?php
$cases = [
    'class One { const Baz = parent::class; } echo "not reached";',
    'class One { public $p = [parent::class]; }',
    'class One { public static $s = parent::class; }',
    'class One { function f($a = parent::class) {} }',
    'interface I { const X = parent::class; }',
    '$o = new class { const X = parent::class; };',
    'class P {} class One extends P { const Baz = parent::class; } var_dump(One::Baz);',
    'trait T { const X = parent::class; } echo "a trait asks its user\n";',
    'class One { function f() { return parent::class; } }',
];
$dir = sys_get_temp_dir() . '/phl-parent-class-' . getmypid();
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
class One { const Baz = parent::class; } echo "not reached"; => [Fatal error: Cannot use "parent" when current class scope has no parent @2|Stack trace:|#0 {main}] 255
class One { public $p = [parent::class]; } => [Fatal error: Cannot use "parent" when current class scope has no parent @2|Stack trace:|#0 {main}] 255
class One { public static $s = parent::class; } => [Fatal error: Cannot use "parent" when current class scope has no parent @2|Stack trace:|#0 {main}] 255
class One { function f($a = parent::class) {} } => [Fatal error: Cannot use "parent" when current class scope has no parent @2|Stack trace:|#0 {main}] 255
interface I { const X = parent::class; } => [Fatal error: Cannot use "parent" when current class scope has no parent @2|Stack trace:|#0 {main}] 255
$o = new class { const X = parent::class; }; => [Fatal error: Cannot use "parent" when current class scope has no parent @2|Stack trace:|#0 {main}] 255
class P {} class One extends P { const Baz = parent::class; } var_dump(One::Baz); => [string(1) "P"] 0
trait T { const X = parent::class; } echo "a trait asks its user\n"; => [a trait asks its user] 0
class One { function f() { return parent::class; } } => [Fatal error: Cannot use "parent" when current class scope has no parent @2|Stack trace:|#0 {main}] 255
