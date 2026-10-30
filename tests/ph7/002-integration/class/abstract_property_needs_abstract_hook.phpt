--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An abstract property whose hooks all have bodies is php's compile fatal
--FILE--
<?php
$cases = [
    'abstract class P { public abstract $p { get { return 1; } set ($v) { } } }',
    'class P { public abstract $p { get => 1; } }',
    "abstract class P {\n public abstract \$p {\n get {\n return 1;\n }\n }\n}",
    'abstract class P { public abstract $p = 1 { get => 1; } }',
    'abstract class P { public abstract $p { get => 1; } } $x = ;',
    'abstract class P { public abstract $p { get; set { } } } echo "ran\n";',
];
$dir = sys_get_temp_dir() . '/phl-abstractnohook-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== ''));
    echo str_replace("\n", " ", $src), " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
abstract class P { public abstract $p { get { return 1; } set ($v) { } } } => [Fatal error: Abstract property P::$p must specify at least one abstract hook @2|Stack trace:|#0 {main}] 255
class P { public abstract $p { get => 1; } } => [Fatal error: Abstract property P::$p must specify at least one abstract hook @2|Stack trace:|#0 {main}] 255
abstract class P {  public abstract $p {  get {  return 1;  }  } } => [Fatal error: Abstract property P::$p must specify at least one abstract hook @6|Stack trace:|#0 {main}] 255
abstract class P { public abstract $p = 1 { get => 1; } } => [Fatal error: Cannot specify default value for virtual hooked property P::$p @2|Stack trace:|#0 {main}] 255
abstract class P { public abstract $p { get => 1; } } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
abstract class P { public abstract $p { get; set { } } } echo "ran\n"; => [ran] 0
