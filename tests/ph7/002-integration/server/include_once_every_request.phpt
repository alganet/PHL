--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: every request includes its files again
--DESCRIPTION--
php starts each request with nothing included and nothing declared, so an
include_once'd file runs on every request, and a file that declares a function
can be included by each one.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvonce_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/lib.php", "<?php echo \"lib ran\\n\"; function from_lib() { return 1; } class FromLib {} const FROMLIB = 2;\n");
file_put_contents("$tmpdir/once.php", "<?php require_once __DIR__ . '/lib.php'; include_once __DIR__ . '/lib.php'; echo from_lib(), FROMLIB, class_exists('FromLib') ? 'c' : '-', \"\\n\";\n");
file_put_contents("$tmpdir/plain.php", "<?php include __DIR__ . '/lib.php'; echo from_lib(), \"\\n\";\n");
file_put_contents("$tmpdir/ev.php", "<?php eval('function from_eval() { return 3; }'); echo from_eval(), \"\\n\";\n");

$port = phpt_free_port(20800);
$fp = popen('"' . $phl . '" -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);
foreach (['/once.php', '/once.php', '/plain.php', '/plain.php', '/ev.php', '/ev.php'] as $uri) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, "GET $uri HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    preg_match('~^HTTP/1\.\d (\d+)~', $out, $m);
    echo $uri, ' [', $m[1] ?? '?', "]\n", substr($out, strpos($out, "\r\n\r\n") + 4);
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);

foreach (['lib.php', 'once.php', 'plain.php', 'ev.php'] as $f) {
    unlink("$tmpdir/$f");
}
rmdir($tmpdir);
?>
--EXPECT--
/once.php [200]
lib ran
12c
/once.php [200]
lib ran
12c
/plain.php [200]
lib ran
1
/plain.php [200]
lib ran
1
/ev.php [200]
3
/ev.php [200]
3
