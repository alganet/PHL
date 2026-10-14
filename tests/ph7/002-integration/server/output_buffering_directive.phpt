--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: output_buffering opens php's own buffer before the script
--DESCRIPTION--
When output_buffering is anything but 0, a request starts inside the
"default output handler" buffer at level 1, whose chunk size is the value
when it is above 1. Output it holds does not send the headers; output past
a chunk is flushed out and does. The directive is not settable from a
script. (php's CLI ignores the directive whenever a php.ini is loaded, so
this is measured under -S, which honours it.)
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
$tmpdir = sys_get_temp_dir() . '/phl_srvob_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/o.php", <<<'PHP'
<?php
$log = [];
set_error_handler(function ($no, $msg) use (&$log) { $log[] = preg_replace('~ \(.*\)~', '', $msg); return true; });
$status = ob_get_status(true);
$level = ob_get_level();
echo "12345";
header("X-A: 1");
$log[] = 'after 5 bytes: ' . var_export(headers_sent(), true);
echo "67890";
header("X-B: 2");
$log[] = 'after 10 bytes: ' . var_export(headers_sent(), true);
$log[] = 'set: ' . var_export(ini_set('output_buffering', '0'), true) . ' get: ' . ini_get('output_buffering');
echo "\n", $level, ' ', json_encode($status), "\n", implode("\n", $log), "\n";
PHP);

foreach (['4096', '8', '1', '0'] as $i => $value) {
    $port = phpt_free_port(20000 + 10 * $i);
    $fp = popen('"' . $phl . '" -d output_buffering=' . $value . ' -d display_errors=0 -d log_errors=0 -S localhost:' . $port
        . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
    $pid = trim(fgets($fp));
    fclose($fp);
    usleep(500000);
    $s = fsockopen('localhost', $port, $errno, $errstr, 5);
    fwrite($s, "GET /o.php HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    [$head, $body] = explode("\r\n\r\n", $out, 2) + [1 => ''];
    $mine = array_filter(explode("\r\n", $head), fn($l) => preg_match('/^X-[AB]:/', $l));
    echo "output_buffering=$value {", implode(', ', $mine), "}\n", $body;
    popen('kill ' . $pid . ' 2>/dev/null', 'r');
    usleep(200000);
}

unlink("$tmpdir/o.php");
rmdir($tmpdir);
?>
--EXPECT--
output_buffering=4096 {X-A: 1, X-B: 2}
1234567890
1 [{"name":"default output handler","type":0,"flags":112,"level":0,"chunk_size":4096,"buffer_size":4096,"buffer_used":0}]
after 5 bytes: false
after 10 bytes: false
set: false get: 4096
output_buffering=8 {X-A: 1}
1234567890
1 [{"name":"default output handler","type":0,"flags":112,"level":0,"chunk_size":8,"buffer_size":4096,"buffer_used":0}]
after 5 bytes: false
Cannot modify header information - headers already sent by
after 10 bytes: true
set: false get: 8
output_buffering=1 {X-A: 1, X-B: 2}
1234567890
1 [{"name":"default output handler","type":0,"flags":112,"level":0,"chunk_size":0,"buffer_size":16384,"buffer_used":0}]
after 5 bytes: false
after 10 bytes: false
set: false get: 1
output_buffering=0 {}
1234567890
0 []
Cannot modify header information - headers already sent by
after 5 bytes: true
Cannot modify header information - headers already sent by
after 10 bytes: true
set: false get: 0
