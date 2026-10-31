--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A readonly trait alias modifier is refused before what follows it
--FILE--
<?php
$cases = [
    'class C { use T { f as readonly protected g; } }',
    'class C { use T { f as readonly g h; } }',
    'class C { use T { f as readonly; g as public 1; } }',
    'class C { use T { g as public 1; f as readonly; } }',
    'class C { use T { f as static protected g; } }',
];
$dir = sys_get_temp_dir() . '/phl-aliasro-' . getmypid();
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
class C { use T { f as readonly protected g; } } => [Fatal error: Cannot use the readonly modifier on a method @2] 255
class C { use T { f as readonly g h; } } => [Fatal error: Cannot use the readonly modifier on a method @2] 255
class C { use T { f as readonly; g as public 1; } } => [Fatal error: Cannot use the readonly modifier on a method @2] 255
class C { use T { g as public 1; f as readonly; } } => [Parse error: syntax error, unexpected integer "1", expecting ";" @2] 255
class C { use T { f as static protected g; } } => [Parse error: syntax error, unexpected identifier "g", expecting ";" @2] 255
