--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure return type with a group after its ? is refused at the (
--FILE--
<?php
$f = function (): (Countable&ArrayAccess)|null { return null; };
var_dump($f());
$cases = [
    '$f = function(): ?(int {};',
    '$f = function(): ?(A&B) {};',
    '$f = function() use ($a): ?(A&B) {};',
    '$f = function(): ?( {};',
];
$dir = sys_get_temp_dir() . '/phl-closurenullgroup-' . getmypid();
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
NULL
$f = function(): ?(int {}; => [Parse error: syntax error, unexpected token "(" @2] 255
$f = function(): ?(A&B) {}; => [Parse error: syntax error, unexpected token "(" @2] 255
$f = function() use ($a): ?(A&B) {}; => [Parse error: syntax error, unexpected token "(" @2] 255
$f = function(): ?( {}; => [Parse error: syntax error, unexpected token "(" @2] 255
