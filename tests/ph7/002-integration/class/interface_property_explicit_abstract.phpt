--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An interface property written abstract is php's compile fatal
--FILE--
<?php
$cases = [
    'interface I { abstract public $prop { get; set; } }',
    'interface I { public abstract int $prop { get; } }',
    'interface I { abstract public $prop; }',
    'interface I { public abstract $prop { get; } } $x = ;',
    'interface I { public $prop { get; } } echo "ran\n";',
];
$dir = sys_get_temp_dir() . '/phl-ifaceabsprop-' . getmypid();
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
interface I { abstract public $prop { get; set; } } => [Fatal error: Property in interface cannot be explicitly abstract. All interface members are implicitly abstract @2|Stack trace:|#0 {main}] 255
interface I { public abstract int $prop { get; } } => [Fatal error: Property in interface cannot be explicitly abstract. All interface members are implicitly abstract @2|Stack trace:|#0 {main}] 255
interface I { abstract public $prop; } => [Fatal error: Property in interface cannot be explicitly abstract. All interface members are implicitly abstract @2|Stack trace:|#0 {main}] 255
interface I { public abstract $prop { get; } } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
interface I { public $prop { get; } } echo "ran\n"; => [ran] 0
