--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A goto into a finally block is refused in php's words
--FILE--
<?php
$cases = [
    'goto a; try { } finally { a: echo 1; }',
    'try { goto a; } finally { if (1) { a: echo 1; } }',
    'try { } finally { goto a; try { } finally { a: echo 1; } }',
    'try { } finally { goto a; } a: echo 1;',
    'try { } finally { goto a; echo 2; a: echo 1, "\n"; }',
];
$dir = sys_get_temp_dir() . '/phl-gotofin-' . getmypid();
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
goto a; try { } finally { a: echo 1; } => [Fatal error: jump into a finally block is disallowed @2|Stack trace:|#0 {main}] 255
try { goto a; } finally { if (1) { a: echo 1; } } => [Fatal error: jump into a finally block is disallowed @2|Stack trace:|#0 {main}] 255
try { } finally { goto a; try { } finally { a: echo 1; } } => [Fatal error: jump into a finally block is disallowed @2|Stack trace:|#0 {main}] 255
try { } finally { goto a; } a: echo 1; => [Fatal error: jump out of a finally block is disallowed @2|Stack trace:|#0 {main}] 255
try { } finally { goto a; echo 2; a: echo 1, "\n"; } => [1] 0
