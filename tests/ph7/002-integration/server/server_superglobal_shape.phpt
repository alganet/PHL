--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: $_SERVER has php -S's keys in php -S's order
--DESCRIPTION--
php's built-in server registers DOCUMENT_ROOT, REMOTE_ADDR and the rest in a
fixed order, then every request header as HTTP_<NAME> in the order it was
sent (Content-Type and Content-Length also under their bare names, just
before), then REQUEST_TIME_FLOAT and REQUEST_TIME. The environment goes into
$_ENV, never into $_SERVER.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvshape_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/s.php", <<<'PHP'
<?php
foreach ($_SERVER as $k => $v) {
    if (in_array($k, ['DOCUMENT_ROOT', 'SCRIPT_FILENAME', 'REMOTE_PORT', 'SERVER_SOFTWARE', 'SERVER_PORT', 'HTTP_HOST'])) {
        $v = '…';
    } elseif (in_array($k, ['REQUEST_TIME', 'REQUEST_TIME_FLOAT'])) {
        $v = gettype($v);
    }
    echo $k, '=', $v, "\n";
}
echo 'ENV ', count($_ENV) > 0 ? 'filled' : 'empty', "\n";
PHP);

$port = phpt_free_port(20850);
$fp = popen('"' . $phl . '" -d variables_order=EGPCS -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);
$requests = [
    "GET /s.php/p/i?x=1 HTTP/1.1\r\nHost: localhost\r\nUser-Agent: ua\r\nX-Custom-Thing: 1\r\nConnection: close\r\n\r\n",
    "POST /s.php HTTP/1.1\r\nHost: localhost\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: 3\r\nConnection: close\r\n\r\na=1",
];
foreach ($requests as $req) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, $req);
    $out = stream_get_contents($s);
    fclose($s);
    echo strtok($req, "\r"), "\n", substr($out, strpos($out, "\r\n\r\n") + 4), "\n";
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/s.php");
rmdir($tmpdir);
?>
--EXPECT--
GET /s.php/p/i?x=1 HTTP/1.1
DOCUMENT_ROOT=…
REMOTE_ADDR=127.0.0.1
REMOTE_PORT=…
SERVER_SOFTWARE=…
SERVER_PROTOCOL=HTTP/1.1
SERVER_NAME=127.0.0.1
SERVER_PORT=…
REQUEST_URI=/s.php/p/i?x=1
REQUEST_METHOD=GET
SCRIPT_NAME=/s.php
SCRIPT_FILENAME=…
PATH_INFO=/p/i
PHP_SELF=/s.php/p/i
QUERY_STRING=x=1
HTTP_HOST=…
HTTP_USER_AGENT=ua
HTTP_X_CUSTOM_THING=1
HTTP_CONNECTION=close
REQUEST_TIME_FLOAT=double
REQUEST_TIME=integer
ENV filled

POST /s.php HTTP/1.1
DOCUMENT_ROOT=…
REMOTE_ADDR=127.0.0.1
REMOTE_PORT=…
SERVER_SOFTWARE=…
SERVER_PROTOCOL=HTTP/1.1
SERVER_NAME=127.0.0.1
SERVER_PORT=…
REQUEST_URI=/s.php
REQUEST_METHOD=POST
SCRIPT_NAME=/s.php
SCRIPT_FILENAME=…
PHP_SELF=/s.php
HTTP_HOST=…
CONTENT_TYPE=application/x-www-form-urlencoded
HTTP_CONTENT_TYPE=application/x-www-form-urlencoded
CONTENT_LENGTH=3
HTTP_CONTENT_LENGTH=3
HTTP_CONNECTION=close
REQUEST_TIME_FLOAT=double
REQUEST_TIME=integer
ENV filled

