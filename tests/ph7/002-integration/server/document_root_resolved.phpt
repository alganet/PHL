--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: -t is resolved to an absolute directory, or refused
--DESCRIPTION--
php resolves the document root when the server starts, so DOCUMENT_ROOT and
SCRIPT_FILENAME are absolute however -t spelled it ("./docs/", "docs/../docs").
A root that does not exist, or is not a directory, is refused on stderr with
exit status 1 before anything listens.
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
if (is_file($phl)) $phl = realpath($phl); // the test changes directory below
$tmpdir = sys_get_temp_dir() . '/phl_srvroot_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
mkdir("$tmpdir/docs");
$real = realpath($tmpdir);
file_put_contents("$tmpdir/docs/i.php", '<?php echo $_SERVER["DOCUMENT_ROOT"], "|", $_SERVER["SCRIPT_FILENAME"], "\n";');
$cwd = getcwd();
chdir($tmpdir);

foreach (['./docs/', 'docs/../docs'] as $i => $root) {
    $port = phpt_free_port(20500 + 10 * $i);
    $fp = popen('"' . $phl . '" -S localhost:' . $port . ' -t ' . $root . ' >/dev/null 2>&1 & echo $!', 'r');
    $pid = trim(fgets($fp));
    fclose($fp);
    usleep(500000);
    $s = fsockopen('localhost', $port, $errno, $errstr, 5);
    fwrite($s, "GET /i.php HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    echo "$root: ", str_replace($real, 'D', explode("\r\n\r\n", $out, 2)[1] ?? '');
    popen('kill ' . $pid . ' 2>/dev/null', 'r');
    usleep(200000);
}

foreach (['nope', 'docs/i.php'] as $root) {
    $lines = [];
    exec('"' . $phl . '" -S localhost:' . phpt_free_port(20550) . ' -t ' . $root . ' 2>&1 >/dev/null', $lines, $rc);
    echo "$root: ", implode(' ', $lines), " (exit $rc)\n";
}

chdir($cwd);
unlink("$tmpdir/docs/i.php");
rmdir("$tmpdir/docs");
rmdir($tmpdir);
?>
--EXPECT--
./docs/: D/docs|D/docs/i.php
docs/../docs: D/docs|D/docs/i.php
nope: Directory nope does not exist. (exit 1)
docs/i.php: docs/i.php is not a directory. (exit 1)
