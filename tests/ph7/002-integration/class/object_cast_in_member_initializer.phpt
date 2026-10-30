--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An object cast in a class member initializer is refused
--FILE--
<?php
$cases = [
    'class X { public $foo = (object) []; }',
    'class X { const C = ( OBJECT ) []; }',
    'class X { public static $s = [1, (object) 1]; }',
    'class X { public $foo = (object) []; } $x = ;',
    'const C = (object) []; function f($a = (object) [1]) { static $s = (object) []; return $a; } var_dump(C, f());',
];
$dir = sys_get_temp_dir() . '/phl-objcast-' . getmypid();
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
class X { public $foo = (object) []; } => [Fatal error: Object casts are not supported in this context @2|Stack trace:|#0 {main}] 255
class X { const C = ( OBJECT ) []; } => [Fatal error: Object casts are not supported in this context @2|Stack trace:|#0 {main}] 255
class X { public static $s = [1, (object) 1]; } => [Fatal error: Object casts are not supported in this context @2|Stack trace:|#0 {main}] 255
class X { public $foo = (object) []; } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
const C = (object) []; function f($a = (object) [1]) { static $s = (object) []; return $a; } var_dump(C, f()); => [object(stdClass)#1 (0) {|}|object(stdClass)#2 (1) {|  ["0"]=>|  int(1)|}] 0
