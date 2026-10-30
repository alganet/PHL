--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A bad simple-interpolation offset names the token php's offset scanner stops at
--FILE--
<?php
$cases = [
    'echo "$arr[\'foo\']";',
    'echo "$arr[\"foo\"]";',
    'echo "$arr[ foo]";',
    'echo "$arr[foo bar]";',
    'echo "$arr[x#]";',
    'echo "$arr[x\\\\]";',
    'echo "$arr[-x]";',
    'echo "$arr[1.5]";',
    'echo "$arr[1x]";',
    'echo "$arr[x$y]";',
    'echo "$arr[-$y]";',
    'echo "$arr[--1]";',
    'echo "$arr[x";',
    'echo "$arr[";',
    'echo "$arr[-";',
    'echo "$arr[x y";',
    "echo <<<E\n\$arr[x\nE;",
    "echo <<<E\na\n\$arr[-\nE;",
];
$dir = sys_get_temp_dir() . '/phl-varoffset-' . getmypid();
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
echo "$arr['foo']"; => [Parse error: syntax error, unexpected string content "", expecting "-" or identifier or variable or number @2] 255
echo "$arr[\"foo\"]"; => [Parse error: syntax error, unexpected string content "", expecting "-" or identifier or variable or number @2] 255
echo "$arr[ foo]"; => [Parse error: syntax error, unexpected string content "", expecting "-" or identifier or variable or number @2] 255
echo "$arr[foo bar]"; => [Parse error: syntax error, unexpected string content "", expecting "]" @2] 255
echo "$arr[x#]"; => [Parse error: syntax error, unexpected string content "", expecting "]" @2] 255
echo "$arr[x\\]"; => [Parse error: syntax error, unexpected string content "", expecting "]" @2] 255
echo "$arr[-x]"; => [Parse error: syntax error, unexpected identifier "x", expecting number @2] 255
echo "$arr[1.5]"; => [Parse error: syntax error, unexpected token ".", expecting "]" @2] 255
echo "$arr[1x]"; => [Parse error: syntax error, unexpected identifier "x", expecting "]" @2] 255
echo "$arr[x$y]"; => [Parse error: syntax error, unexpected variable "$y", expecting "]" @2] 255
echo "$arr[-$y]"; => [Parse error: syntax error, unexpected variable "$y", expecting number @2] 255
echo "$arr[--1]"; => [Parse error: syntax error, unexpected token "-", expecting number @2] 255
echo "$arr[x"; => [Parse error: syntax error, unexpected double-quote mark, expecting "]" @2] 255
echo "$arr["; => [Parse error: syntax error, unexpected double-quote mark, expecting "-" or identifier or variable or number @2] 255
echo "$arr[-"; => [Parse error: syntax error, unexpected double-quote mark, expecting number @2] 255
echo "$arr[x y"; => [Parse error: syntax error, unexpected string content "", expecting "]" @2] 255
echo <<<E
$arr[x
E; => [Parse error: syntax error, unexpected string content "", expecting "]" @3] 255
echo <<<E
a
$arr[-
E; => [Parse error: syntax error, unexpected string content "", expecting number @4] 255
