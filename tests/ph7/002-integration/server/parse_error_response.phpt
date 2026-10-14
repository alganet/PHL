--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a script that does not compile answers as php's request does
--DESCRIPTION--
php compiles the requested script inside the request, so its parse error or
compile-time fatal is that request's answer: a 200 carrying the HTML display
copy, or with display off "HTTP/1.0 500 Internal Server Error" and no body,
with X-Powered-By and the default Content-type either way, and the log copy in
the server's log. The server used to answer with a page of its own.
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
$tmpdir = sys_get_temp_dir() . '/phl_srvparse_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
$real = realpath($tmpdir);
file_put_contents("$tmpdir/p.php", '<?php $x = ;');
file_put_contents("$tmpdir/k.php", '<?php echo "ok\n";');

foreach (['1', '0'] as $i => $display) {
    $port = phpt_free_port(20700 + 10 * $i);
    $fp = popen('"' . $phl . '" -d display_errors=' . $display . ' -d log_errors=1 -S localhost:' . $port
        . ' -t "' . $tmpdir . '" >/dev/null 2>"' . $tmpdir . '/server.log" & echo $!', 'r');
    $pid = trim(fgets($fp));
    fclose($fp);
    usleep(500000);
    echo "display_errors=$display\n";
    foreach (['p', 'k', 'p'] as $f) {
        $s = fsockopen('localhost', $port, $errno, $errstr, 5);
        fwrite($s, "GET /$f.php HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
        $out = stream_get_contents($s);
        fclose($s);
        [$head, $body] = explode("\r\n\r\n", $out, 2) + [1 => ''];
        $lines = explode("\r\n", $head);
        $mine = array_filter($lines, fn($l) => preg_match('/^(X-Powered-By|Content-type):/i', $l));
        echo "  $f: ", $lines[0], ' {', str_replace(PHP_VERSION, 'V', implode(', ', $mine)), "}\n",
            str_replace([$real, $tmpdir], 'D', $body);
    }
    popen('kill ' . $pid . ' 2>/dev/null', 'r');
    usleep(300000);
    echo "  logged: ", substr_count(file_get_contents("$tmpdir/server.log"), 'PHP Parse error:  syntax error'), "\n";
    unlink("$tmpdir/server.log");
}

unlink("$tmpdir/p.php");
unlink("$tmpdir/k.php");
rmdir($tmpdir);
?>
--EXPECT--
display_errors=1
  p: HTTP/1.1 200 OK {X-Powered-By: PHP/V, Content-type: text/html; charset=UTF-8}
<br />
<b>Parse error</b>:  syntax error, unexpected token &quot;;&quot; in <b>D/p.php</b> on line <b>1</b><br />
  k: HTTP/1.1 200 OK {X-Powered-By: PHP/V, Content-type: text/html; charset=UTF-8}
ok
  p: HTTP/1.1 200 OK {X-Powered-By: PHP/V, Content-type: text/html; charset=UTF-8}
<br />
<b>Parse error</b>:  syntax error, unexpected token &quot;;&quot; in <b>D/p.php</b> on line <b>1</b><br />
  logged: 2
display_errors=0
  p: HTTP/1.0 500 Internal Server Error {X-Powered-By: PHP/V, Content-type: text/html; charset=UTF-8}
  k: HTTP/1.1 200 OK {X-Powered-By: PHP/V, Content-type: text/html; charset=UTF-8}
ok
  p: HTTP/1.0 500 Internal Server Error {X-Powered-By: PHP/V, Content-type: text/html; charset=UTF-8}
  logged: 2
