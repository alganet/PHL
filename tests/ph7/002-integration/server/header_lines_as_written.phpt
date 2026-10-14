--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a header line goes out as the script wrote it
--DESCRIPTION--
php keeps a header() line byte for byte, less its trailing whitespace: the
spaces or tab after the colon, the name's own case, a bare `Name:`, and a
line with no colon at all. headers_list() reports the same lines. Replacing
a header drops the old line and adds the new one at the END of the list,
after every other; the rest keep their order.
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
$tmpdir = sys_get_temp_dir() . '/phl_srvhline_' . getmypid();
require __DIR__ . '/free_port.inc';
$port = phpt_free_port(20200);
mkdir($tmpdir);
file_put_contents("$tmpdir/h.php", <<<'PHP'
<?php
header("CONTENT-TYPE:   image/png");
header("X-A:1");
header("X-B: 2");
header("X-C:\tt");
header("Foo");
header("X-A: again");
header("x-b: 3", false);
header("X-Empty:");
header("X-Sp:   ");
echo json_encode(array_values(array_filter(headers_list(), fn($h) => stripos($h, 'X-Powered-By:') !== 0))), "\n";
PHP);

$fp = popen('"' . $phl . '" -S localhost:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);

$s = fsockopen('localhost', $port, $errno, $errstr, 5);
fwrite($s, "GET /h.php HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
$out = stream_get_contents($s);
fclose($s);
[$head, $body] = explode("\r\n\r\n", $out, 2) + [1 => ''];
foreach (array_slice(explode("\r\n", $head), 1) as $line) {
    if (!preg_match('/^(Date|Host|Connection|X-Powered-By|Server|Content-Length):/i', $line)) {
        echo json_encode($line), "\n";
    }
}
echo $body;

popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/h.php");
rmdir($tmpdir);
?>
--EXPECT--
"CONTENT-TYPE:   image\/png"
"X-B: 2"
"X-C:\tt"
"Foo"
"X-A: again"
"x-b: 3"
"X-Empty:"
"X-Sp:"
["CONTENT-TYPE:   image\/png","X-B: 2","X-C:\tt","Foo","X-A: again","x-b: 3","X-Empty:","X-Sp:"]
