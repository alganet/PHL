--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a fatal error with display off answers 500
--DESCRIPTION--
When a request dies of a fatal error (an uncaught exception, an undefined
function, a TypeError) while display_errors is off, nothing has been sent and
the response is still at 200, php sets "HTTP/1.0 500 Internal Server Error".
error_reporting does not matter. Output already sent (output_buffering=0, php's own default, is pinned) or a
code the script set keeps what was there, and with display_errors on the error is shown in
a 200.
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
$tmpdir = sys_get_temp_dir() . '/phl_srvfatal_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
$scripts = [
    'uncaught' => 'throw new Exception("x");',
    'undefined' => 'undefined_fn();',
    'output' => 'echo "out"; throw new Exception("x");',
    'code' => 'http_response_code(404); throw new Exception("x");',
    'reporting' => 'error_reporting(0); throw new Exception("x");',
    'typeerror' => 'function f(): int { return "a"; } f();',
    'fine' => 'echo "ok";',
];
foreach ($scripts as $name => $code) file_put_contents("$tmpdir/$name.php", "<?php $code");

foreach (['0', '1'] as $i => $display) {
    $port = phpt_free_port(20400 + 10 * $i);
    $fp = popen('"' . $phl . '" -d display_errors=' . $display . ' -d log_errors=0 -d output_buffering=0 -S localhost:' . $port
        . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
    $pid = trim(fgets($fp));
    fclose($fp);
    usleep(500000);
    echo "display_errors=$display\n";
    foreach (array_keys($scripts) as $name) {
        $s = fsockopen('localhost', $port, $errno, $errstr, 5);
        fwrite($s, "GET /$name.php HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
        $out = stream_get_contents($s);
        fclose($s);
        echo "  $name: ", strtok($out, "\r\n"), "\n";
    }
    popen('kill ' . $pid . ' 2>/dev/null', 'r');
    usleep(200000);
}

foreach (array_keys($scripts) as $name) unlink("$tmpdir/$name.php");
rmdir($tmpdir);
?>
--EXPECT--
display_errors=0
  uncaught: HTTP/1.0 500 Internal Server Error
  undefined: HTTP/1.0 500 Internal Server Error
  output: HTTP/1.1 200 OK
  code: HTTP/1.1 404 Not Found
  reporting: HTTP/1.0 500 Internal Server Error
  typeerror: HTTP/1.0 500 Internal Server Error
  fine: HTTP/1.1 200 OK
display_errors=1
  uncaught: HTTP/1.1 200 OK
  undefined: HTTP/1.1 200 OK
  output: HTTP/1.1 200 OK
  code: HTTP/1.1 404 Not Found
  reporting: HTTP/1.1 200 OK
  typeerror: HTTP/1.1 200 OK
  fine: HTTP/1.1 200 OK
