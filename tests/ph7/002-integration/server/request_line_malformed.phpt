--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a request line php's parser refuses gets no reply
--DESCRIPTION--
php's request parser takes a target of its URL bytes only (0x21..0x7E: a
control byte, DEL or any byte past ASCII refuses the request, a raw UTF-8
character included) and an `H...` protocol whose major version is 1..999 and
minor 0..999, ending the line. A refused request closes the connection
unanswered -- even under a method the server would answer with 501.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvreqline_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/s.php", "<?php echo 'ok';\n");
$port = phpt_free_port(21900, 50);
$fp = popen('"' . $phl . '" -n -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 50; $t++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($probe !== false) { fclose($probe); break; }
    usleep(100000);
}
$lines = [
    "GET /s.php\xff HTTP/1.1", "GET /s.php\x7f HTTP/1.1", "GET /s.\tphp HTTP/1.1", "GET /s.php?\xc3\xa9 HTTP/1.1",
    "GET x HTTP/1.1", "GET 1.2/x HTTP/1.1", "GET /s.php FOO", "GET /s.php HTTP/1.1000", "GET /s.php HTTP/0.9",
    "GET /s.php HTTP/1.1 ", "GET /s.php XTTP/1.1", "PURGE /s.php\xff HTTP/1.1",
    "GET /s.php??a=1 HTTP/1.1", "GET /s.php?a#b?c#d HTTP/1.1", "GET /s.php  HTTP/1.1", "GET /s.php Hxxxx1.1",
    "GET /s.php HTTP/2.0", "PURGE /s.php HTTP/1.1",
];
foreach ($lines as $line) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, "$line\r\nHost: localhost\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    echo addcslashes($line, "\0..\37\177..\377"), ': ', $out === '' ? '(closed)' : strtok($out, "\r\n"), "\n";
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/s.php");
rmdir($tmpdir);
?>
--EXPECT--
GET /s.php\377 HTTP/1.1: (closed)
GET /s.php\177 HTTP/1.1: (closed)
GET /s.\tphp HTTP/1.1: (closed)
GET /s.php?\303\251 HTTP/1.1: (closed)
GET x HTTP/1.1: (closed)
GET 1.2/x HTTP/1.1: (closed)
GET /s.php FOO: (closed)
GET /s.php HTTP/1.1000: (closed)
GET /s.php HTTP/0.9: (closed)
GET /s.php HTTP/1.1 : (closed)
GET /s.php XTTP/1.1: (closed)
PURGE /s.php\377 HTTP/1.1: (closed)
GET /s.php??a=1 HTTP/1.1: HTTP/1.1 200 OK
GET /s.php?a#b?c#d HTTP/1.1: HTTP/1.1 200 OK
GET /s.php  HTTP/1.1: HTTP/1.1 200 OK
GET /s.php Hxxxx1.1: HTTP/1.1 200 OK
GET /s.php HTTP/2.0: HTTP/2.0 200 OK
PURGE /s.php HTTP/1.1: HTTP/1.1 501 Not Implemented