--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parent hook call takes a literal property name in braces
--FILE--
<?php
$cases = [
    'class P {} class C extends P { public $a { get { return parent::${0}::get(); } } }',
    'class P {} class C extends P { public $a { get { return parent::${"b"}::get(); } } }',
    'class P {} class C extends P { public $a { get { return parent::${"a"}::set(1); } } }',
    'class P {} class C extends P { public $a { get { return parent::${"a"}::get(...); } } }',
    'class P {} class C extends P { function f() { return parent::${"a"}::get(); } }',
    'class P { public $a = 5; } class C extends P { public $a { get { return parent::${"a"}::get(); } } } var_dump((new C)->a);',
];
$dir = sys_get_temp_dir() . '/phl-hookbrace-' . getmypid();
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
class P {} class C extends P { public $a { get { return parent::${0}::get(); } } } => [Fatal error: Must not use parent::$0::get() in a different property ($a) @2|Stack trace:|#0 {main}] 255
class P {} class C extends P { public $a { get { return parent::${"b"}::get(); } } } => [Fatal error: Must not use parent::$b::get() in a different property ($a) @2|Stack trace:|#0 {main}] 255
class P {} class C extends P { public $a { get { return parent::${"a"}::set(1); } } } => [Fatal error: Must not use parent::$a::set() in a different property hook (get) @2|Stack trace:|#0 {main}] 255
class P {} class C extends P { public $a { get { return parent::${"a"}::get(...); } } } => [Fatal error: Cannot create Closure for parent property hook call @2|Stack trace:|#0 {main}] 255
class P {} class C extends P { function f() { return parent::${"a"}::get(); } } => [Fatal error: Must not use parent::$a::get() outside a property hook @2|Stack trace:|#0 {main}] 255
class P { public $a = 5; } class C extends P { public $a { get { return parent::${"a"}::get(); } } } var_dump((new C)->a); => [NULL] 0
