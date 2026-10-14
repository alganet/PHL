--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a request runs from its script's own directory
--DESCRIPTION--
Outside the CLI php changes into the directory of the script it executes
(php_execute_script), so under -S getcwd() is that directory and a relative
file name finds the script's siblings, whatever directory the server was
started from.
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
$tmpdir = sys_get_temp_dir() . '/phl_srvcwd_' . getmypid();
require __DIR__ . '/free_port.inc';
$port = phpt_free_port(20600);
mkdir($tmpdir);
mkdir("$tmpdir/deep");
$real = realpath($tmpdir);
$script = '<?php echo getcwd(), " ", file_exists("sibling.txt") ? "sibling" : "-", "\n";';
file_put_contents("$tmpdir/top.php", $script);
file_put_contents("$tmpdir/deep/c.php", $script);
file_put_contents("$tmpdir/deep/sibling.txt", "x");

$fp = popen('"' . $phl . '" -S localhost:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);

foreach (['/top.php', '/deep/c.php', '/deep/c.php/extra', '/top.php'] as $u) {
    $s = fsockopen('localhost', $port, $errno, $errstr, 5);
    fwrite($s, "GET $u HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    echo "$u: ", str_replace($real, 'D', explode("\r\n\r\n", $out, 2)[1] ?? '');
}

popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/top.php");
unlink("$tmpdir/deep/c.php");
unlink("$tmpdir/deep/sibling.txt");
rmdir("$tmpdir/deep");
rmdir($tmpdir);
?>
--EXPECT--
/top.php: D -
/deep/c.php: D/deep sibling
/deep/c.php/extra: D/deep sibling
/top.php: D -
