--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A set hook parameter typed twice over is php's duplicate-type fatal, not a syntax error
--FILE--
<?php
$cases = [
    'class B { public int $p { set(int|int $v) {} } }',
    'class B { public B $p { set(self|B $v) {} } }',
    'class B { public ?int $p { set(?int|null $v) {} } }',
    'class B { public int $p { set(int|int $v) {} } } $x = ;',
    'class B { public int $p { set(int|  $v) {} } }',
    'class B { public int|string $p { set(int|string $v) {} } } echo "ran\n";',
];
$dir = sys_get_temp_dir() . '/phl-hookdup-' . getmypid();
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
class B { public int $p { set(int|int $v) {} } } => [Fatal error: Duplicate type int is redundant @2|Stack trace:|#0 {main}] 255
class B { public B $p { set(self|B $v) {} } } => [Fatal error: Duplicate type B is redundant @2|Stack trace:|#0 {main}] 255
class B { public ?int $p { set(?int|null $v) {} } } => [Parse error: syntax error, unexpected token "|", expecting variable @2] 255
class B { public int $p { set(int|int $v) {} } } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
class B { public int $p { set(int|  $v) {} } } => [Parse error: syntax error, unexpected variable "$v" @2] 255
class B { public int|string $p { set(int|string $v) {} } } echo "ran\n"; => [ran] 0
