--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A strict_types declare in the alternative block syntax is parsed down to its enddeclare
--FILE--
<?php
$cases = [
    'declare(strict_types=1): echo 1; enddeclare;',
    'declare(strict_types=1): goto a; a: echo 1;',
    'declare(strict_types=1): $y = ; enddeclare;',
    'declare(strict_types=1): echo 1; enddeclare; $x = ;',
    'declare(strict_types=1): echo 1; enddeclare',
    'declare(strict_types=1) { echo 1; }',
];
$dir = sys_get_temp_dir() . '/phl-strictaltblock-' . getmypid();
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
declare(strict_types=1): echo 1; enddeclare; => [Fatal error: strict_types declaration must not use block mode @2|Stack trace:|#0 {main}] 255
declare(strict_types=1): goto a; a: echo 1; => [Parse error: syntax error, unexpected end of file @3] 255
declare(strict_types=1): $y = ; enddeclare; => [Parse error: syntax error, unexpected token ";" @2] 255
declare(strict_types=1): echo 1; enddeclare; $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
declare(strict_types=1): echo 1; enddeclare => [Parse error: syntax error, unexpected end of file, expecting ";" @3] 255
declare(strict_types=1) { echo 1; } => [Fatal error: strict_types declaration must not use block mode @2|Stack trace:|#0 {main}] 255
