--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: SERVER_SOFTWARE has php's shape
--DESCRIPTION--
php's built-in server names itself "<name>/<version> (Development Server)"
in SERVER_SOFTWARE, for a script and for a router alike.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvsoft_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
$probe = "echo preg_replace('#^[A-Za-z]+/[0-9][^ ]* #', '<name>/<version> ', \$_SERVER['SERVER_SOFTWARE']), \"\\n\";";
file_put_contents("$tmpdir/s.php", "<?php $probe\n");
file_put_contents("$tmpdir/router.php", "<?php if (\$_SERVER['REQUEST_URI'] === '/r') { $probe return true; } return false;\n");
$port = phpt_free_port(22200, 50);
$fp = popen('"' . $phl . '" -n -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" "' . $tmpdir . '/router.php" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 100; $t++) {
    $sock = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($sock !== false) { fclose($sock); break; }
    usleep(100000);
}
foreach (['/s.php', '/r'] as $path) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, "GET $path HTTP/1.1\r\nHost: localhost\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    echo "$path: ", substr($out, strpos($out, "\r\n\r\n") + 4);
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/s.php");
unlink("$tmpdir/router.php");
rmdir($tmpdir);
?>
--EXPECT--
/s.php: <name>/<version> (Development Server)
/r: <name>/<version> (Development Server)