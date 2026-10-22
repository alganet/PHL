--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a request's resources are numbered from 2, after the script's own stream
--DESCRIPTION--
php's cli-server registers no STDIN, STDOUT or STDERR, and opens the requested
script as a stream, which is resource 1. So a request's first fopen() is
resource 3 -- its default context took 2 -- and every request starts over.
--SKIPIF--
<?php
$fp = popen("curl --version 2>/dev/null", "r");
$out = fgets($fp);
fclose($fp);
if (strlen($out) == 0) { echo "skip curl not available"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvresnum_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/r.php", '<?php $a = fopen(__FILE__, "r"); $b = fopen("php://memory", "r"); echo (int)$b, " ", (int)$a, " ", (int)stream_context_get_default(), "\n";');

$port = phpt_free_port(20950);
$fp = popen('"' . $phl . '" -S localhost:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);
for ($i = 0; $i < 2; $i++) {
    $s = fsockopen('localhost', $port, $errno, $errstr, 5);
    fwrite($s, "GET /r.php HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    echo explode("\r\n\r\n", $out, 2)[1] ?? '';
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);

unlink("$tmpdir/r.php");
rmdir($tmpdir);
?>
--EXPECT--
4 3 2
4 3 2
