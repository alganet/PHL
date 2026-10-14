--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: what a router that returns false printed is kept
--DESCRIPTION--
php runs a router and the file it declines as one request. Ahead of a
script, the router's output is the start of the script's body. Ahead of a
static file or the 404 page it goes out first: under its own headers when
its output already sent them (output_buffering=0), bare when it was still
buffered, since php shuts the router's request down discarding headers not
yet sent.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvrdecl_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/router.php", "<?php echo \"router-out\\n\"; return false;\n");
file_put_contents("$tmpdir/f.txt", "static-file\n");
file_put_contents("$tmpdir/s.php", "<?php echo \"script-out\\n\";\n");

foreach (['0', '4096'] as $i => $value) {
    $port = phpt_free_port(20400 + 10 * $i);
    $fp = popen('"' . $phl . '" -d output_buffering=' . $value . ' -S 127.0.0.1:' . $port
        . ' -t "' . $tmpdir . '" "' . $tmpdir . '/router.php" >/dev/null 2>&1 & echo $!', 'r');
    $pid = trim(fgets($fp));
    fclose($fp);
    usleep(500000);
    foreach (['/f.txt', '/s.php', '/missing.txt'] as $uri) {
        $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
        fwrite($s, "GET $uri HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
        $out = stream_get_contents($s);
        fclose($s);
        echo "output_buffering=$value $uri\n";
        foreach (explode("\n", str_replace("\r", '', $out)) as $line) {
            if (preg_match('~^HTTP/1\.\d (\d+)~', $line, $m)) {
                echo "  [status $m[1]]\n";
            } elseif (preg_match('~^(router-out|static-file|script-out)$~', $line)) {
                echo "  $line\n";
            }
        }
    }
    popen('kill ' . $pid . ' 2>/dev/null', 'r');
    usleep(200000);
}

foreach (['router.php', 'f.txt', 's.php'] as $f) {
    unlink("$tmpdir/$f");
}
rmdir($tmpdir);
?>
--EXPECT--
output_buffering=0 /f.txt
  [status 200]
  router-out
  [status 200]
  static-file
output_buffering=0 /s.php
  [status 200]
  router-out
  script-out
output_buffering=0 /missing.txt
  [status 200]
  router-out
  [status 404]
output_buffering=4096 /f.txt
  router-out
  [status 200]
  static-file
output_buffering=4096 /s.php
  [status 200]
  router-out
  script-out
output_buffering=4096 /missing.txt
  router-out
  [status 404]
