--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: the request log names connections, statuses and fatal errors as php's does
--DESCRIPTION--
php's server log says when it accepts a connection and when it closes it
(and when a client closed without a request), names the status the response
went out with, and appends to the request's line ` - <message> in <file> on
line <n>` when the request ended in an error of a fatal class -- an uncaught
throw, a compile error -- or, for an error page, strerror(errno), which its
path lookup leaves at ENOENT. An unknown method is logged NOTIMPLEMENTED.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvlog_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/w.php", "<?php echo \$undef;\n");
file_put_contents("$tmpdir/fe.php", "<?php nofn();\n");
file_put_contents("$tmpdir/bad.php", "<?php echo \"x\" \"y\";\n");
file_put_contents("$tmpdir/n4.php", "<?php http_response_code(404);\n");
file_put_contents("$tmpdir/a.txt", "x\n");
$port = phpt_free_port(22400, 50);
$log = "$tmpdir/server.log";
$fp = popen('"' . $phl . '" -n -d display_errors=0 -d log_errors=1 -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >"' . $log . '" 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
/* ready once the banner is out: a probe connection would be logged too */
for ($t = 0; $t < 100; $t++) {
    clearstatcache();
    if (is_file($log) && strpos(file_get_contents($log), 'started') !== false) { break; }
    usleep(100000);
}
$s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
fclose($s);   /* a connection that sends nothing */
usleep(300000);
foreach (['GET /w.php', 'GET /fe.php', 'GET /bad.php', 'GET /n4.php', 'GET /a.txt', 'GET /nope', 'DELETE /a.txt', 'PURGE /a.txt', 'get /'] as $line) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, "$line HTTP/1.1\r\nHost: localhost\r\n\r\n");
    stream_get_contents($s);
    fclose($s);
    usleep(100000);
}
usleep(300000);
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(300000);
foreach (file($log, FILE_IGNORE_NEW_LINES) as $l) {
    if ((!preg_match('/^\[[^\]]+\] (.*)$/', $l, $m) && !preg_match('/^(Stack trace:|#\d|  thrown)/', $l))
        || strpos($l, 'Development Server') !== false) {
        continue;   /* the start-up banner, the shutdown line */
    }
    $text = $m[1] ?? $l;
    $text = preg_replace('/^127\.0\.0\.1:\d+/', 'ADDR', $text);
    echo str_replace($tmpdir, '%DIR%', $text), "\n";
    unset($m);
}
foreach (['w.php', 'fe.php', 'bad.php', 'n4.php', 'a.txt', 'server.log'] as $f) {
    unlink("$tmpdir/$f");
}
rmdir($tmpdir);
?>
--EXPECT--
ADDR Accepted
ADDR Closed without sending a request; it was probably just an unused speculative preconnection
ADDR Closing
ADDR Accepted
PHP Warning:  Undefined variable $undef in %DIR%/w.php on line 1
ADDR [200]: GET /w.php
ADDR Closing
ADDR Accepted
PHP Fatal error:  Uncaught Error: Call to undefined function nofn() in %DIR%/fe.php:1
Stack trace:
#0 {main}
  thrown in %DIR%/fe.php on line 1
ADDR [500]: GET /fe.php - Uncaught Error: Call to undefined function nofn() in %DIR%/fe.php:1
Stack trace:
#0 {main}
  thrown in %DIR%/fe.php on line 1
ADDR Closing
ADDR Accepted
PHP Parse error:  syntax error, unexpected double-quoted string "y", expecting "," or ";" in %DIR%/bad.php on line 1
ADDR [500]: GET /bad.php - syntax error, unexpected double-quoted string "y", expecting "," or ";" in %DIR%/bad.php on line 1
ADDR Closing
ADDR Accepted
ADDR [404]: GET /n4.php
ADDR Closing
ADDR Accepted
ADDR [200]: GET /a.txt
ADDR Closing
ADDR Accepted
ADDR [404]: GET /nope - No such file or directory
ADDR Closing
ADDR Accepted
ADDR [405]: DELETE /a.txt - No such file or directory
ADDR Closing
ADDR Accepted
ADDR [501]: NOTIMPLEMENTED /a.txt - No such file or directory
ADDR Closing
ADDR Accepted
ADDR Invalid request (Malformed HTTP request)
ADDR Closing