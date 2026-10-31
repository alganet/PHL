--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The echo of a <?= tag cannot name a trait method in an adaptation
--FILE--
<?php
$cases = [
    'trait T { function x() {} } class C { use T { x as y ?><?= as e; } }',
    'class C { use T { x as public ?><?=; } }',
    'trait T { function x() {} } class C { use T { x as y; ?><?= } }',
    'trait T { function echo() { return "echo method"; } } class C { use T { echo as e; } } echo (new C)->e(), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-shortecho-' . getmypid();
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
trait T { function x() {} } class C { use T { x as y ?><?= as e; } } => [Parse error: Cannot use "<?=" as an identifier @2] 255
class C { use T { x as public ?><?=; } } => [Parse error: Cannot use "<?=" as an identifier @2] 255
trait T { function x() {} } class C { use T { x as y; ?><?= } } => [Parse error: syntax error, unexpected token ";" @2] 255
trait T { function echo() { return "echo method"; } } class C { use T { echo as e; } } echo (new C)->e(), "\n"; => [echo method] 0
