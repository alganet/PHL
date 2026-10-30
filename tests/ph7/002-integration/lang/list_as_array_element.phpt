--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A list() element of an array that is no target is a compile fatal
--FILE--
<?php
$cases = [
    '[list($a)];',
    '$x = ["k" => list($a)];',
    'f(array(list($a)));',
    '[list($a), 1]; $x = ;',
    'list($a, list($b)) = [1, [2]]; [$c, [$d]] = [3, [4]]; echo $a, $b, $c, $d, "\n";',
];
$dir = sys_get_temp_dir() . '/phl-listelem-' . getmypid();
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
[list($a)]; => [Fatal error: Cannot use list() as standalone expression @2|Stack trace:|#0 {main}] 255
$x = ["k" => list($a)]; => [Fatal error: Cannot use list() as standalone expression @2|Stack trace:|#0 {main}] 255
f(array(list($a))); => [Fatal error: Cannot use list() as standalone expression @2|Stack trace:|#0 {main}] 255
[list($a), 1]; $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
list($a, list($b)) = [1, [2]]; [$c, [$d]] = [3, [4]]; echo $a, $b, $c, $d, "\n"; => [1234] 0
