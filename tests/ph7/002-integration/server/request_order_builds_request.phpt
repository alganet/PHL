--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: $_REQUEST is merged in request_order's order, variables_order gates the tracks
--DESCRIPTION--
php_auto_globals_create_request merges $_GET, $_POST and $_COOKIE in the order
request_order names them (variables_order's when it is unset; an empty one
builds nothing), recursively for keys both hold as arrays and overwriting any
other -- an integer key too. A track variables_order does not name is empty.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvreq_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/i.php", "<?php \$r = \$_REQUEST; if (isset(\$_REQUEST['k'])) { \$_REQUEST['k']['new'] = 1; }\n"
    . "echo json_encode([\$r, count(\$_GET), count(\$_POST), count(\$_COOKIE), \$_GET['k'] ?? null]), \"\\n\";\n");
$body = 'a=post&p=pv&k[x]=p1&k[z]=p3&arr[]=1';
$req = "POST /i.php?a=get&g=gv&k[x]=g1&k[w]=g4&arr[]=0 HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n"
    . "Cookie: a=cookie; c=cv; k[y]=c2\r\nContent-Type: application/x-www-form-urlencoded\r\n"
    . "Content-Length: " . strlen($body) . "\r\n\r\n" . $body;
foreach (['', '-d request_order=PG', '-d request_order=c', '-d "request_order="', '-d variables_order=EPCS', '-d variables_order=gc'] as $i => $ini) {
    // a port of its own for each server: the last one's may still be in TIME_WAIT
    $port = phpt_free_port(21100 + $i * 50, 50);
    $fp = popen('"' . $phl . '" -n ' . $ini . ' -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
    $pid = trim(fgets($fp));
    fclose($fp);
    // wait for the server to listen (a loaded machine is slow to start one)
    for ($t = 0; $t < 50; $t++) {
        $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
        if ($probe !== false) {
            fclose($probe);
            break;
        }
        usleep(100000);
    }
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, $req);
    $out = stream_get_contents($s);
    fclose($s);
    echo $ini === '' ? '(defaults)' : $ini, ': ', substr($out, strpos($out, "\r\n\r\n") + 4);
    popen('kill ' . $pid . ' 2>/dev/null', 'r');
    usleep(300000);
}
unlink("$tmpdir/i.php");
rmdir($tmpdir);
?>
--EXPECT--
(defaults): [{"a":"cookie","g":"gv","k":{"x":"p1","w":"g4","z":"p3","y":"c2"},"arr":["1"],"p":"pv","c":"cv"},4,4,3,{"x":"g1","w":"g4"}]
-d request_order=PG: [{"a":"get","p":"pv","k":{"x":"g1","z":"p3","w":"g4"},"arr":["0"],"g":"gv"},4,4,3,{"x":"g1","w":"g4"}]
-d request_order=c: [{"a":"cookie","c":"cv","k":{"y":"c2"}},4,4,3,{"x":"g1","w":"g4"}]
-d "request_order=": [[],4,4,3,{"x":"g1","w":"g4"}]
-d variables_order=EPCS: [{"a":"cookie","p":"pv","k":{"x":"p1","z":"p3","y":"c2"},"arr":["1"],"c":"cv"},0,4,3,null]
-d variables_order=gc: [{"a":"cookie","g":"gv","k":{"x":"g1","w":"g4","y":"c2"},"arr":["0"],"c":"cv"},4,0,3,{"x":"g1","w":"g4"}]
