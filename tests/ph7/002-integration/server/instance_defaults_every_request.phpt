--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: every request resolves a class's instance defaults again
--DESCRIPTION--
php starts each request with nothing resolved, so a class's instance
defaults are evaluated by each request's first `new`. The server kept the
first request's resolved defaults in value slots the next request's reset
handed back, so a later `new` copied whatever value took those slots
(here, strings the script had built), and get_class_vars() listed them.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$phl = realpath($phl) ?: $phl;
$tmpdir = sys_get_temp_dir() . '/phl_srvdefs_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/index.php", <<<'PHP'
<?php
define('KX', 'kx-' . (isset($_GET['n']) ? 'q' : 'r'));
class C { public $x = KX; public $arr = [KX, 2]; }
$junk = [];
for ($i = 0; $i < 50; $i++) { $junk[] = "junk$i"; $v = "v$i"; }
$o = new C;
echo json_encode([$o->x, $o->arr, get_class_vars('C')]), "\n";
PHP);

$port = phpt_free_port(21010);
$fp = popen('"' . $phl . '" -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
foreach (['/?n=1', '/', '/?n=1', '/?n=1'] as $uri) {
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
    preg_match('~^HTTP/1\.\d (\d+)~', $out, $m);
    echo $uri, ' [', $m[1] ?? '?', '] ', substr($out, strpos($out, "\r\n\r\n") + 4);
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);

unlink("$tmpdir/index.php");
rmdir($tmpdir);
?>
--EXPECT--
/?n=1 [200] ["kx-q",["kx-q",2],{"x":"kx-q","arr":["kx-q",2]}]
/ [200] ["kx-r",["kx-r",2],{"x":"kx-r","arr":["kx-r",2]}]
/?n=1 [200] ["kx-q",["kx-q",2],{"x":"kx-q","arr":["kx-q",2]}]
/?n=1 [200] ["kx-q",["kx-q",2],{"x":"kx-q","arr":["kx-q",2]}]