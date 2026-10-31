--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The enum keyword after an operand, or before as, is refused like php
--FILE--
<?php
$cases = [
    'foreach (enum as $k => $v) {}',
    'echo $a enum b;',
    '$x = f(1 enum b: 2);',
    '$x = match ($a) { 1 => 3 enum default => 4 };',
    'class E { const X = 1 enum public $p; }',
    'enum E: int { case A = 1 enum case B = 2; }',
    'const enum = 1; echo enum, "\n";',
];
$dir = sys_get_temp_dir() . '/phl-enumafter-' . getmypid();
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
foreach (enum as $k => $v) {} => [Parse error: syntax error, unexpected token "enum" @2] 255
echo $a enum b; => [Parse error: syntax error, unexpected token "enum", expecting "," or ";" @2] 255
$x = f(1 enum b: 2); => [Parse error: syntax error, unexpected token "enum", expecting ")" @2] 255
$x = match ($a) { 1 => 3 enum default => 4 }; => [Parse error: syntax error, unexpected token "enum", expecting "}" @2] 255
class E { const X = 1 enum public $p; } => [Parse error: syntax error, unexpected token "enum", expecting "," or ";" @2] 255
enum E: int { case A = 1 enum case B = 2; } => [Parse error: syntax error, unexpected token "enum", expecting ";" @2] 255
const enum = 1; echo enum, "\n"; => [1] 0
