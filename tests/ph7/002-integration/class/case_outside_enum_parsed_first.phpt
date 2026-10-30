--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A case outside an enum is parsed before its compile fatal, which a later syntax error beats
--FILE--
<?php
$cases = [
    'class A { case X; }',
    'interface I { case X = 1; }',
    'class A { case const X = 1; }',
    'trait T { case public $x; }',
    'class A { case }',
    'class A { case 1; }',
    'class A { case $x; }',
    'class A { case X, Y; }',
    'class A { case X = 1 2; }',
    'class A { case X = ; }',
    'class A { case X; function f() { $x = ; } }',
    'class A { case X; } $y = ;',
    'class A { case X; public function f() {} } echo "ran\n";',
];
$dir = sys_get_temp_dir() . '/phl-caseoutside-' . getmypid();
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
class A { case X; } => [Fatal error: Case can only be used in enums @2|Stack trace:|#0 {main}] 255
interface I { case X = 1; } => [Fatal error: Case can only be used in enums @2|Stack trace:|#0 {main}] 255
class A { case const X = 1; } => [Parse error: syntax error, unexpected identifier "X", expecting ";" @2] 255
trait T { case public $x; } => [Parse error: syntax error, unexpected variable "$x", expecting ";" @2] 255
class A { case } => [Parse error: syntax error, unexpected token "}" @2] 255
class A { case 1; } => [Parse error: syntax error, unexpected integer "1" @2] 255
class A { case $x; } => [Parse error: syntax error, unexpected variable "$x" @2] 255
class A { case X, Y; } => [Parse error: syntax error, unexpected token ",", expecting ";" @2] 255
class A { case X = 1 2; } => [Parse error: syntax error, unexpected integer "2", expecting ";" @2] 255
class A { case X = ; } => [Parse error: syntax error, unexpected token ";" @2] 255
class A { case X; function f() { $x = ; } } => [Parse error: syntax error, unexpected token ";" @2] 255
class A { case X; } $y = ; => [Parse error: syntax error, unexpected token ";" @2] 255
class A { case X; public function f() {} } echo "ran\n"; => [Fatal error: Case can only be used in enums @2|Stack trace:|#0 {main}] 255
