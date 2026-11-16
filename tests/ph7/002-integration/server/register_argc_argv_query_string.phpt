--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
POLICY DIVERGENCE the scope policy: register_argc_argv=1 derives no argv from a request (PHL half)
--DESCRIPTION--
Turning register_argc_argv on under a server makes php derive $_SERVER['argv']
and $_SERVER['argc'] from the query string (split on '+'), and php 8.5
deprecates exactly that: "Deriving $_SERVER['argv'] from the query string is
deprecated", at every request. Its only effect is a deprecation, so the scope
policy leaves it out: the directive reads as set and a request has no argv.
php's half is the _zend twin.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
if (function_exists('zend_version')) { echo "skip PHL half of the twin pair; php's behaviour is in the _zend twin"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$phl = realpath($phl) ?: $phl;
$tmpdir = sys_get_temp_dir() . '/phl_srvargv_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/index.php", <<<'PHP'
<?php
set_error_handler(function ($n, $m) { echo "[$n] $m\n"; return true; });
echo json_encode([ini_get('register_argc_argv'), $_SERVER['argv'] ?? null, $_SERVER['argc'] ?? null]), "\n";
PHP);

$port = phpt_free_port(21030);
$fp = popen('"' . $phl . '" -n -d register_argc_argv=1 -d display_errors=1 -d html_errors=0 -S 127.0.0.1:' . $port
    . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
foreach (['/?a+b%20c+d=e', '/'] as $uri) {
    for ($try = 0; $try < 50; $try++) {
        $s = @fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
        if ($s) {
            break;
        }
        usleep(100000);
    }
    fwrite($s, "GET $uri HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    echo $uri, "\n", trim(substr($out, strpos($out, "\r\n\r\n") + 4)), "\n";
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/index.php");
rmdir($tmpdir);
?>
--EXPECT--
/?a+b%20c+d=e
["1",null,null]
/
["1",null,null]