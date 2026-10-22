--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a request has no STDIN, STDOUT or STDERR constant
--DESCRIPTION--
php's cli-server is not the CLI: it defines none of the three standard-stream
constants, so a request that names one meets an undefined constant. The
php://stderr stream itself still opens. Every request starts that way.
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
$tmpdir = sys_get_temp_dir() . '/phl_srvstdio_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/s.php", '<?php var_dump(defined("STDIN"), defined("STDOUT"), defined("STDERR"));'
    . ' try { var_dump(STDERR); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }'
    . ' var_dump(is_resource(fopen("php://stderr", "w")));');

$port = phpt_free_port(20960);
$fp = popen('"' . $phl . '" -S localhost:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);
for ($i = 0; $i < 2; $i++) {
    $s = fsockopen('localhost', $port, $errno, $errstr, 5);
    fwrite($s, "GET /s.php HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    echo explode("\r\n\r\n", $out, 2)[1] ?? '';
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);

unlink("$tmpdir/s.php");
rmdir($tmpdir);
?>
--EXPECT--
bool(false)
bool(false)
bool(false)
Error: Undefined constant "STDERR"
bool(true)
bool(false)
bool(false)
bool(false)
Error: Undefined constant "STDERR"
bool(true)
