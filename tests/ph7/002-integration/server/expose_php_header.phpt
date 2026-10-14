--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: expose_php names the engine in every response
--DESCRIPTION--
With expose_php on, php's default, a web request starts with
`X-Powered-By: PHP/<PHP_VERSION>` already in its headers, first in
headers_list(). A script can remove it; -d expose_php=0 never adds it, and
the directive is not settable from a script.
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
$tmpdir = sys_get_temp_dir() . '/phl_srvexpose_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/y.php", '<?php header("X-A: 1"); echo str_replace(PHP_VERSION, "V", json_encode(headers_list())), "\n";');
file_put_contents("$tmpdir/x.php", '<?php header_remove("X-Powered-By"); echo json_encode(headers_list()), " ", var_export(ini_set("expose_php", "0"), true), "\n";');

foreach (['', '-d expose_php=0'] as $i => $opt) {
    $port = phpt_free_port(20300 + 10 * $i);
    $fp = popen('"' . $phl . '" ' . $opt . ' -S localhost:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
    $pid = trim(fgets($fp));
    fclose($fp);
    usleep(500000);
    echo "[$opt]\n";
    foreach (['y', 'x'] as $f) {
        $s = fsockopen('localhost', $port, $errno, $errstr, 5);
        fwrite($s, "GET /$f.php HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
        $out = stream_get_contents($s);
        fclose($s);
        [$head, $body] = explode("\r\n\r\n", $out, 2) + [1 => ''];
        $mine = array_filter(explode("\r\n", $head), fn($l) => preg_match('/^X-/', $l));
        echo str_replace(PHP_VERSION, 'V', implode(', ', $mine)), " | ", $body;
    }
    popen('kill ' . $pid . ' 2>/dev/null', 'r');
    usleep(200000);
}

unlink("$tmpdir/y.php");
unlink("$tmpdir/x.php");
rmdir($tmpdir);
?>
--EXPECT--
[]
X-Powered-By: PHP/V, X-A: 1 | ["X-Powered-By: PHP\/V","X-A: 1"]
 | [] false
[-d expose_php=0]
X-A: 1 | ["X-A: 1"]
 | [] false
