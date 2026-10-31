--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A pipe as a list() target is a function return value in write context
--FILE--
<?php
$cases = [
    'list($a |> f) = [1];',
    '[$a |> f] = [1];',
    '[$a, [$b |> f]] = [1, [2]];',
    '["k" => $a |> f] = ["k" => 1];',
    '[$a |> $o->m] = [1];',
    '[$a, $b] = [1 |> (fn($x) => $x + 1), 3]; echo $a, $b, "\n";',
];
$dir = sys_get_temp_dir() . '/phl-pipelist-' . getmypid();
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
list($a |> f) = [1]; => [Fatal error: Can't use function return value in write context @2|Stack trace:|#0 {main}] 255
[$a |> f] = [1]; => [Fatal error: Can't use function return value in write context @2|Stack trace:|#0 {main}] 255
[$a, [$b |> f]] = [1, [2]]; => [Fatal error: Can't use function return value in write context @2|Stack trace:|#0 {main}] 255
["k" => $a |> f] = ["k" => 1]; => [Fatal error: Can't use function return value in write context @2|Stack trace:|#0 {main}] 255
[$a |> $o->m] = [1]; => [Fatal error: Can't use function return value in write context @2|Stack trace:|#0 {main}] 255
[$a, $b] = [1 |> (fn($x) => $x + 1), 3]; echo $a, $b, "\n"; => [23] 0
