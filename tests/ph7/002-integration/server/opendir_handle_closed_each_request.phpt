--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a directory handle a request leaves open is closed when the request ends
--DESCRIPTION--
php closes every resource a request still holds when it ends, and the handle
opendir() remembers for readdir() with no argument is one of them: it stays
open after the script drops its own variable. This engine closed neither, so
one long-lived server process kept a descriptor (and the C library's DIR) for
every request that called opendir().
--SKIPIF--
<?php
if (!is_dir('/proc/self/fd')) { echo "skip needs /proc/self/fd"; }
$fp = popen("curl --version 2>/dev/null", "r");
$out = fgets($fp);
fclose($fp);
if (strlen($out) == 0) { echo "skip curl not available"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvopendir_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/r.php", '<?php echo count(scandir("/proc/self/fd")), "\n"; $d = opendir(__DIR__); $e = opendir(__DIR__); unset($d);');

$port = phpt_free_port(20990);
$fp = popen('"' . $phl . '" -S localhost:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);
$counts = [];
for ($i = 0; $i < 4; $i++) {
    $s = fsockopen('localhost', $port, $errno, $errstr, 5);
    fwrite($s, "GET /r.php HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    $counts[] = (int)(explode("\r\n\r\n", $out, 2)[1] ?? -1);
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
echo $counts[0] > 0 ? "answered\n" : "no answer\n";
echo $counts[3] - $counts[1], "\n";

unlink("$tmpdir/r.php");
rmdir($tmpdir);
?>
--EXPECT--
answered
0
