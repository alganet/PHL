--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: the first byte of the body sends the headers
--DESCRIPTION--
Under output_buffering=0 (php's own default, forced here because a
php.ini often sets 4096) php -S has no output buffer of its own, so the first
output sends the headers. A header(), http_response_code(), setcookie() or session_name()
after it is refused with php's warning, and headers_sent() names where the
body began. Output held by ob_start() does not count until it is flushed out,
and an empty echo does not count at all. The warnings are caught by a
handler, so php's display format does not enter into it.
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
$tmpdir = sys_get_temp_dir() . '/phl_srvhsent_' . getmypid();
require __DIR__ . '/free_port.inc';
$port = phpt_free_port(19900);
mkdir($tmpdir);
file_put_contents("$tmpdir/h.php", <<<'PHP'
<?php
set_error_handler(function ($no, $msg) { echo '[', preg_replace('/ \(.*\)/', '', $msg), ']'; return true; });
switch ($_GET['c'] ?? '') {
case 'a': echo "x"; header("X-A: 1"); var_dump(headers_sent($f, $l), basename($f), $l); break;
case 'b': echo "x"; http_response_code(404); var_dump(http_response_code()); break;
case 'c': echo "x"; session_name('Q'); setcookie('a', 'b'); break;
case 'd': ob_start(); echo "x"; header("X-B: 2"); var_dump(headers_sent()); ob_end_flush(); header("X-C: 3"); break;
case 'e': header("X-D: 4"); var_dump(headers_sent()); echo "y"; var_dump(headers_sent()); break;
case 'f': echo ""; header("X-E: 5"); var_dump(headers_sent()); break;
case 'g': print "p"; header("X-F: 6"); break;
case 'h': ?>inline<?php header("X-G: 7"); break;
case 'i': ob_start(); echo "z"; ob_end_clean(); header("X-H: 8"); var_dump(headers_sent()); break;
}
PHP);

$fp = popen('"' . $phl . '" -d output_buffering=0 -S localhost:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);

foreach (['a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i'] as $c) {
    $s = fsockopen('localhost', $port, $errno, $errstr, 5);
    fwrite($s, "GET /h.php?c=$c HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    [$head, $body] = explode("\r\n\r\n", $out, 2) + [1 => ''];
    $lines = explode("\r\n", $head);
    $mine = array_filter($lines, fn($l) => preg_match('/^(X-[A-H]|Set-Cookie):/i', $l));
    echo "$c: ", strtok($lines[0], "\r\n"), ' {', implode(', ', $mine), "}\n", $body, "\n";
}

popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/h.php");
rmdir($tmpdir);
?>
--EXPECT--
a: HTTP/1.1 200 OK {}
x[Cannot modify header information - headers already sent by]bool(true)
string(5) "h.php"
int(4)

b: HTTP/1.1 200 OK {}
x[http_response_code(): Cannot set response code - headers already sent]int(200)

c: HTTP/1.1 200 OK {}
x[session_name(): Session name cannot be changed after headers have already been sent][Cannot modify header information - headers already sent by]
d: HTTP/1.1 200 OK {X-B: 2}
xbool(false)
[Cannot modify header information - headers already sent by]
e: HTTP/1.1 200 OK {X-D: 4}
bool(false)
ybool(true)

f: HTTP/1.1 200 OK {X-E: 5}
bool(false)

g: HTTP/1.1 200 OK {}
p[Cannot modify header information - headers already sent by]
h: HTTP/1.1 200 OK {}
inline[Cannot modify header information - headers already sent by]
i: HTTP/1.1 200 OK {X-H: 8}
bool(false)

