--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: the log copy of a diagnostic is not part of the response
--DESCRIPTION--
With log_errors on, php -S writes the log copy of a warning to its own log
(its stderr), never into the response. The server had no error stream of
its own, so the copy fell back to the program output: the body. Here the
display copy is off and the body carries only what the script printed,
while the server's log names the warning.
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
$tmpdir = sys_get_temp_dir() . '/phl_srvlog_' . getmypid();
require __DIR__ . '/free_port.inc';
$port = phpt_free_port(20100);
mkdir($tmpdir);
file_put_contents("$tmpdir/l.php", '<?php echo "a"; trigger_error("logged-w1", E_USER_WARNING); echo "b\n";');

$fp = popen('"' . $phl . '" -d display_errors=0 -d log_errors=1 -S localhost:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>"'
    . $tmpdir . '/server.log" & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);

$s = fsockopen('localhost', $port, $errno, $errstr, 5);
fwrite($s, "GET /l.php HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
$out = stream_get_contents($s);
fclose($s);
echo explode("\r\n\r\n", $out, 2)[1] ?? '';

popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(300000);
$log = file_get_contents("$tmpdir/server.log");
echo 'logged: ', substr_count($log, 'PHP Warning:  logged-w1 in '), "\n";
unlink("$tmpdir/l.php");
unlink("$tmpdir/server.log");
rmdir($tmpdir);
?>
--EXPECT--
ab
logged: 1
