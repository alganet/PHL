--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
CLI: an ini directive written with blanks before its name still applies
--DESCRIPTION--
php's ini entry trims the directive name at both ends, so a php.ini line or
a -d with spaces in front of the name sets that directive (and a -d value
that opens with a blank keeps it, inside the quotes php's CLI adds). The
blanks in front of the name were kept as part of it, and the line set
nothing.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the cases are run through a POSIX shell"; }
?>
--FILE--
<?php
$bin = getenv('PHPT_TARGET_EXECUTABLE');
$bin = realpath($bin) ?: $bin;
$dir = sys_get_temp_dir() . '/phl_inilead_' . getmypid();
mkdir($dir);
file_put_contents("$dir/a.ini", "  precision = 7\n");
file_put_contents("$dir/b.ini", " precision =\" 9 \"\n");
file_put_contents("$dir/c.ini", "  x[a]=1\nprecision=5\n");
$probe = escapeshellarg('echo json_encode([ini_get("precision"), get_cfg_var("precision")]), "\n";');
foreach (['-c a.ini', '-c b.ini', '-c c.ini', "-n -d ' precision=9'", "-n -d ' precision = 9 '"] as $args) {
    exec('cd "' . $dir . '" && "' . $bin . '" ' . $args . ' -r ' . $probe . ' 2>&1', $out, $rc);
    echo "\$ $args [$rc] ", implode("\n", $out), "\n";
    $out = [];
}
foreach (['a.ini', 'b.ini', 'c.ini'] as $f) {
    unlink("$dir/$f");
}
rmdir($dir);
?>
--EXPECT--
$ -c a.ini [0] ["7","7"]
$ -c b.ini [0] [" 9 "," 9 "]
$ -c c.ini [0] ["5","5"]
$ -n -d ' precision=9' [0] ["9","9"]
$ -n -d ' precision = 9 ' [0] [" 9 "," 9 "]