--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
-n runs without a php.ini, and still reads the one -c names
--DESCRIPTION--
php's -n stops the php.ini search; -d still applies, and so does a file -c
names, on either side of it.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-dash-n-' . getmypid();
@mkdir($dir);
file_put_contents("$dir/p.ini", "precision=5\n");
file_put_contents("$dir/s.php", '<?php echo ini_get("precision"), "\n";');
foreach (['-n', '-n -d precision=7', '-n -c ' . escapeshellarg("$dir/p.ini"), '-c ' . escapeshellarg("$dir/p.ini") . ' -n'] as $opts) {
    echo $opts === '-n' || $opts === '-n -d precision=7' ? $opts : str_replace(escapeshellarg("$dir/p.ini"), 'p.ini', $opts), ": ";
    passthru(escapeshellarg(PHP_BINARY) . ' ' . $opts . ' ' . escapeshellarg("$dir/s.php"));
}
unlink("$dir/p.ini");
unlink("$dir/s.php");
rmdir($dir);
--EXPECT--
-n: 14
-n -d precision=7: 7
-n -c p.ini: 5
-c p.ini -n: 5
