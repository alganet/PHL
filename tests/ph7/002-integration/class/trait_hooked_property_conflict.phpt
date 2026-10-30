--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A hooked property composed twice from a trait is refused
--FILE--
<?php
$cases = [
    'trait T { public $prop { get { return 1; } } } class C { use T; public $prop { get { return 2; } } }',
    'trait T { public $prop; } class C { use T; public $prop { get { return 2; } } }',
    'trait T { public $prop { get { return 1; } } } class C { use T; public $prop; }',
    'trait T { public $prop { get { return 1; } } } trait U { public $prop { get { return 1; } } } class C { use T, U; }',
    'trait T { public $prop { get { return 1; } } } class C { use T; } var_dump((new C)->prop);',
    'trait T { public $p = 1; } class C { use T; public $p = 1; } echo "same plain definition\n";',
    'class P { private $prop = 0; } trait T { public $prop { get { return 7; } } } class C extends P { use T; } var_dump((new C)->prop);',
];
$dir = sys_get_temp_dir() . '/phl-traithook-' . getmypid();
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
trait T { public $prop { get { return 1; } } } class C { use T; public $prop { get { return 2; } } } => [Fatal error: C and T define the same hooked property ($prop) in the composition of C. Conflict resolution between hooked properties is currently not supported. Class was composed @2|Stack trace:|#0 {main}] 255
trait T { public $prop; } class C { use T; public $prop { get { return 2; } } } => [Fatal error: C and T define the same hooked property ($prop) in the composition of C. Conflict resolution between hooked properties is currently not supported. Class was composed @2|Stack trace:|#0 {main}] 255
trait T { public $prop { get { return 1; } } } class C { use T; public $prop; } => [Fatal error: C and T define the same hooked property ($prop) in the composition of C. Conflict resolution between hooked properties is currently not supported. Class was composed @2|Stack trace:|#0 {main}] 255
trait T { public $prop { get { return 1; } } } trait U { public $prop { get { return 1; } } } class C { use T, U; } => [Fatal error: T and U define the same hooked property ($prop) in the composition of C. Conflict resolution between hooked properties is currently not supported. Class was composed @2|Stack trace:|#0 {main}] 255
trait T { public $prop { get { return 1; } } } class C { use T; } var_dump((new C)->prop); => [int(1)] 0
trait T { public $p = 1; } class C { use T; public $p = 1; } echo "same plain definition\n"; => [same plain definition] 0
class P { private $prop = 0; } trait T { public $prop { get { return 7; } } } class C extends P { use T; } var_dump((new C)->prop); => [int(7)] 0
