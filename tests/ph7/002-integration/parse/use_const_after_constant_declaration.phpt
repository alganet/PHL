--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A use const is refused a name a constant declaration already took
--FILE--
<?php
$cases = [
    'const bar = 42; use const foo\bar; echo "accepted\n";',
    'const bar = 42; use const foo\x as bar; echo "accepted\n";',
    'const a = 1, bar = 2; use const foo\{x, bar}; echo "accepted\n";',
    'namespace ab; const bar = 1; use const foo\bar; echo "accepted\n";',
    'namespace a\b; const bar = 1; use const foo\bar; echo "accepted\n";',
    'namespace Ab; const bar = 1; use const foo\bar; echo "accepted\n";',
    'namespace ab; const bar = 1; use const AB\bar; echo "accepted\n";',
    'const bar = 1; use const foo\BAR; echo "accepted\n";',
    'define("bar", 1); use const foo\bar; echo "accepted\n";',
    'use const foo\bar; const bar = 42; echo "accepted\n";',
];
$dir = sys_get_temp_dir() . '/phl-useconst-' . getmypid();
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
const bar = 42; use const foo\bar; echo "accepted\n"; => [Fatal error: Cannot use const foo\bar as bar because the name is already in use @2|Stack trace:|#0 {main}] 255
const bar = 42; use const foo\x as bar; echo "accepted\n"; => [Fatal error: Cannot use const foo\x as bar because the name is already in use @2|Stack trace:|#0 {main}] 255
const a = 1, bar = 2; use const foo\{x, bar}; echo "accepted\n"; => [Fatal error: Cannot use const foo\bar as bar because the name is already in use @2|Stack trace:|#0 {main}] 255
namespace ab; const bar = 1; use const foo\bar; echo "accepted\n"; => [Fatal error: Cannot use const foo\bar as bar because the name is already in use @2|Stack trace:|#0 {main}] 255
namespace a\b; const bar = 1; use const foo\bar; echo "accepted\n"; => [Fatal error: Cannot use const foo\bar as bar because the name is already in use @2|Stack trace:|#0 {main}] 255
namespace Ab; const bar = 1; use const foo\bar; echo "accepted\n"; => [accepted] 0
namespace ab; const bar = 1; use const AB\bar; echo "accepted\n"; => [accepted] 0
const bar = 1; use const foo\BAR; echo "accepted\n"; => [accepted] 0
define("bar", 1); use const foo\bar; echo "accepted\n"; => [accepted] 0
use const foo\bar; const bar = 42; echo "accepted\n"; => [Fatal error: Cannot declare const bar because the name is already in use @2|Stack trace:|#0 {main}] 255
