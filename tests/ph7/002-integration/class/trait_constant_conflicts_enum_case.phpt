--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait constant named like an enum case refuses the trait
--FILE--
<?php
$cases = [
    'trait X { const Up = 1; } enum Direction { use X; case Up; case Down; }',
    'trait X { const Up = 1; } enum Direction: int { use X; case Up = 1; }',
    'trait X { public const Up = 1; } enum Direction { case Up; use X; }',
    'trait X { const Other = 1; } enum Direction { use X; case Up; } echo Direction::Other, "\n";',
];
$dir = sys_get_temp_dir() . '/phl-trait-enum-' . getmypid();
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
trait X { const Up = 1; } enum Direction { use X; case Up; case Down; } => [Fatal error: Cannot use trait X, because X::Up conflicts with enum case Direction::Up @2|Stack trace:|#0 {main}] 255
trait X { const Up = 1; } enum Direction: int { use X; case Up = 1; } => [Fatal error: Cannot use trait X, because X::Up conflicts with enum case Direction::Up @2|Stack trace:|#0 {main}] 255
trait X { public const Up = 1; } enum Direction { case Up; use X; } => [Fatal error: Cannot use trait X, because X::Up conflicts with enum case Direction::Up @2|Stack trace:|#0 {main}] 255
trait X { const Other = 1; } enum Direction { use X; case Up; } echo Direction::Other, "\n"; => [1] 0
