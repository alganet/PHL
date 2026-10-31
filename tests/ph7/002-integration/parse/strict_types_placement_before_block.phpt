--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A late block-form strict_types declaration is refused for its place first
--FILE--
<?php
$cases = [
    'echo 1; declare(strict_types=1) { }',
    'function f() {} declare(strict_types=1) { echo 2; }',
    'echo 1; declare(strict_types=1): enddeclare;',
    'declare(strict_types=1) { }',
    'echo 1; declare(strict_types=1);',
];
$dir = sys_get_temp_dir() . '/phl-strict-place-' . getmypid();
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
echo 1; declare(strict_types=1) { } => [Fatal error: strict_types declaration must be the very first statement in the script @2|Stack trace:|#0 {main}] 255
function f() {} declare(strict_types=1) { echo 2; } => [Fatal error: strict_types declaration must be the very first statement in the script @2|Stack trace:|#0 {main}] 255
echo 1; declare(strict_types=1): enddeclare; => [Fatal error: strict_types declaration must be the very first statement in the script @2|Stack trace:|#0 {main}] 255
declare(strict_types=1) { } => [Fatal error: strict_types declaration must not use block mode @2|Stack trace:|#0 {main}] 255
echo 1; declare(strict_types=1); => [Fatal error: strict_types declaration must be the very first statement in the script @2|Stack trace:|#0 {main}] 255
