--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum backed by array, callable, void or never is php's backing-type fatal
--FILE--
<?php
$cases = [
    'enum E : array { case A; }',
    'enum E : callable { case A; }',
    'enum E : ?array { case A; }',
    'enum E : int|array { case A; }',
    'enum E : array implements I { case A; }',
    'enum E : void { case A; }',
    'enum E : never { case A; }',
    'enum E : array { case A; } $x = ;',
    'enum E : string { case A = "a"; } echo E::A->value, "\n";',
];
$dir = sys_get_temp_dir() . '/phl-enumback-' . getmypid();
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
enum E : array { case A; } => [Fatal error: Enum backing type must be int or string, array given @2|Stack trace:|#0 {main}] 255
enum E : callable { case A; } => [Fatal error: Enum backing type must be int or string, callable given @2|Stack trace:|#0 {main}] 255
enum E : ?array { case A; } => [Fatal error: Enum backing type must be int or string, ?array given @2|Stack trace:|#0 {main}] 255
enum E : int|array { case A; } => [Fatal error: Enum backing type must be int or string, array|int given @2|Stack trace:|#0 {main}] 255
enum E : array implements I { case A; } => [Fatal error: Enum backing type must be int or string, array given @2|Stack trace:|#0 {main}] 255
enum E : void { case A; } => [Fatal error: Enum backing type must be int or string, void given @2|Stack trace:|#0 {main}] 255
enum E : never { case A; } => [Fatal error: Enum backing type must be int or string, never given @2|Stack trace:|#0 {main}] 255
enum E : array { case A; } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
enum E : string { case A = "a"; } echo E::A->value, "\n"; => [a] 0
