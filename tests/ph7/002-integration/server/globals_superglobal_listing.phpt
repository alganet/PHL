--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: $GLOBALS lists _SERVER only once the script names it, and no argv
--DESCRIPTION--
php's built-in server has no argv or argc, and builds _SERVER the way it
builds _ENV and _REQUEST: in the order the compiled script first names them.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvglob_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/i.php", "<?php echo implode(',', array_keys(\$GLOBALS)), '|', implode(',', array_keys(get_defined_vars())), \"\\n\";\n");
file_put_contents("$tmpdir/j.php", "<?php \$x = \$_SERVER['REQUEST_URI'] . \$_REQUEST['a'] . (\$_ENV['b'] ?? '');\necho implode(',', array_keys(\$GLOBALS)), \"\\n\";\n");

$port = phpt_free_port(20750);
$fp = popen('"' . $phl . '" -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);
foreach (['/i.php', '/j.php?a=1', '/i.php'] as $uri) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, "GET $uri HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    echo $uri, ': ', substr($out, strpos($out, "\r\n\r\n") + 4);
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);

foreach (['i.php', 'j.php'] as $f) {
    unlink("$tmpdir/$f");
}
rmdir($tmpdir);
?>
--EXPECT--
/i.php: _GET,_POST,_COOKIE,_FILES|_GET,_POST,_COOKIE,_FILES
/j.php?a=1: _GET,_POST,_COOKIE,_FILES,_SERVER,_REQUEST,_ENV,x
/i.php: _GET,_POST,_COOKIE,_FILES|_GET,_POST,_COOKIE,_FILES
