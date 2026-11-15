--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a repeated request header is one entry, joined with ", "
--DESCRIPTION--
php's server keeps one entry per header name, in any case: a repeat is
appended to the first with ", " (a repeated Set-Cookie replaces it) and the
entry keeps the first one's place in $_SERVER. $_COOKIE is parsed from the
one Cookie entry, so a cookie after the join belongs to the value before it.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvhdrs_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/h.php", <<<'PHP'
<?php
foreach ($_SERVER as $k => $v) if (str_starts_with($k, 'HTTP_') || str_starts_with($k, 'CONTENT_')) echo "$k=", json_encode($v), "\n";
echo 'cookie: ', json_encode($_COOKIE), "\n";
PHP);
$port = phpt_free_port(22150, 50);
$fp = popen('"' . $phl . '" -n -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 100; $t++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($probe !== false) { fclose($probe); break; }
    usleep(100000);
}
$requests = [
    "GET /h.php HTTP/1.1\r\nHost: h\r\nAccept: a\r\nX-A: 1\r\naccept: b\r\nACCEPT:\r\nSet-Cookie: s1\r\nset-cookie: s2\r\n\r\n",
    "POST /h.php HTTP/1.1\r\nHost: h\r\nContent-Type: text/plain\r\ncontent-type: x/y\r\nContent-Length: 2\r\n\r\nab",
    "GET /h.php HTTP/1.1\r\nHost: h\r\nCookie: c=1\r\nCookie: d=2; c=3\r\ncookie: e=4\r\n\r\n",
    "GET /h.php HTTP/1.1\r\nHost: h\r\nCookie: a=1; b=2\r\n\r\n",
];
foreach ($requests as $req) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, $req);
    $out = stream_get_contents($s);
    fclose($s);
    echo substr($out, strpos($out, "\r\n\r\n") + 4), "==\n";
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/h.php");
rmdir($tmpdir);
?>
--EXPECT--
HTTP_HOST="h"
HTTP_ACCEPT="a, b, "
HTTP_X_A="1"
HTTP_SET_COOKIE="s2"
cookie: []
==
HTTP_HOST="h"
CONTENT_TYPE="text\/plain, x\/y"
HTTP_CONTENT_TYPE="text\/plain, x\/y"
CONTENT_LENGTH="2"
HTTP_CONTENT_LENGTH="2"
cookie: []
==
HTTP_HOST="h"
HTTP_COOKIE="c=1, d=2; c=3, e=4"
cookie: {"c":"1, d=2"}
==
HTTP_HOST="h"
HTTP_COOKIE="a=1; b=2"
cookie: {"a":"1","b":"2"}
==