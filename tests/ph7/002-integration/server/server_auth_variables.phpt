--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: Basic credentials become PHP_AUTH_USER/PW, Digest ones PHP_AUTH_DIGEST
--DESCRIPTION--
php decodes a Basic Authorization header into PHP_AUTH_USER and PHP_AUTH_PW
(split at the first ':'), passes what follows a Digest scheme as
PHP_AUTH_DIGEST, and adds nothing for any other scheme. The header itself is
HTTP_AUTHORIZATION either way.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvauth_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/a.php", '<?php foreach ($_SERVER as $k => $v) { if (str_contains($k, "AUTH")) echo $k, "=", $v, "\n"; }');

$port = phpt_free_port(20900);
$fp = popen('"' . $phl . '" -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);
foreach (['Basic ' . base64_encode('alice:p:w'), 'basic ' . base64_encode('nocolon'),
          'Digest username="bob", realm="r"', 'Bearer tok'] as $auth) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, "GET /a.php HTTP/1.1\r\nHost: localhost\r\nAuthorization: $auth\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    echo "-- $auth\n", substr($out, strpos($out, "\r\n\r\n") + 4);
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/a.php");
rmdir($tmpdir);
?>
--EXPECT--
-- Basic YWxpY2U6cDp3
HTTP_AUTHORIZATION=Basic YWxpY2U6cDp3
PHP_AUTH_USER=alice
PHP_AUTH_PW=p:w
-- basic bm9jb2xvbg==
HTTP_AUTHORIZATION=basic bm9jb2xvbg==
-- Digest username="bob", realm="r"
HTTP_AUTHORIZATION=Digest username="bob", realm="r"
PHP_AUTH_DIGEST=username="bob", realm="r"
-- Bearer tok
HTTP_AUTHORIZATION=Bearer tok
