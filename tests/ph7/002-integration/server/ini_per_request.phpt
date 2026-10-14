--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a request's ini changes end with the request
--DESCRIPTION--
php restores every directive at the end of a request, so the next request
of the same script starts from the startup values. The server reuses one
compiled VM per script, and that VM kept whatever the last run had set:
ini_set(), set_include_path(), error_reporting(), session_name() and the
default zone date_default_timezone_set() latches. Each request reports
whether it saw the startup value, then changes all of them.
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
$tmpdir = sys_get_temp_dir() . '/phl_srvini_' . getmypid();
require __DIR__ . '/free_port.inc';
$port = phpt_free_port(19700);
mkdir($tmpdir);
file_put_contents("$tmpdir/i.php", <<<'PHP'
<?php
ob_start();
$now = [
    'default_charset' => ini_get('default_charset'),
    'precision' => ini_get('precision'),
    'include_path' => get_include_path(),
    'user_agent' => ini_get('user_agent'),
    'error_reporting' => error_reporting(),
    'session.name' => session_name(),
    'timezone' => date_default_timezone_get(),
    'date.timezone' => ini_get('date.timezone'),
];
$file = sys_get_temp_dir() . '/' . basename(__DIR__) . '.first';
if (!is_file($file)) {
    file_put_contents($file, serialize($now));
    echo "first\n";
} else {
    $first = unserialize(file_get_contents($file));
    foreach ($now as $k => $v) {
        echo $k, ': ', $v === $first[$k] ? 'startup' : 'CHANGED', "\n";
    }
}
ini_set('default_charset', 'x');
ini_set('precision', 3);
set_include_path('/nowhere');
ini_set('user_agent', 'ua');
error_reporting(E_ERROR);
session_name('OTHER');
date_default_timezone_set('Europe/Paris');
ini_set('date.timezone', 'Asia/Tokyo');
PHP);

$fp = popen('"' . $phl . '" -S localhost:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);

for ($i = 1; $i <= 3; $i++) {
    $s = fsockopen('localhost', $port, $errno, $errstr, 5);
    fwrite($s, "GET /i.php HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    echo "request $i:\n", explode("\r\n\r\n", $out, 2)[1] ?? '';
}

popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
@unlink(sys_get_temp_dir() . '/' . basename($tmpdir) . '.first');
unlink("$tmpdir/i.php");
rmdir($tmpdir);
?>
--EXPECT--
request 1:
first
request 2:
default_charset: startup
precision: startup
include_path: startup
user_agent: startup
error_reporting: startup
session.name: startup
timezone: startup
date.timezone: startup
request 3:
default_charset: startup
precision: startup
include_path: startup
user_agent: startup
error_reporting: startup
session.name: startup
timezone: startup
date.timezone: startup
