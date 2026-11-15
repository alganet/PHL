--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: php://input reads the request body
--DESCRIPTION--
php keeps the raw body of a request, whatever its method and content type, cut
to its Content-Length, byte for byte (leading and trailing blanks included),
and php://input reads it from the start at every open. A GET has none.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvinput_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/i.php", "<?php echo json_encode([\$_SERVER['REQUEST_METHOD'], file_get_contents('php://input'), "
    . "bin2hex(file_get_contents('php://input')), \$_POST]), \"\\n\";\n");
$port = phpt_free_port(21400, 50);
$fp = popen('"' . $phl . '" -n -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 50; $t++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($probe !== false) { fclose($probe); break; }
    usleep(100000);
}
$bodies = [
    ['POST', 'application/json', '{"a":1}'],
    ['POST', 'text/plain', "  a b \n\n"],
    ['PUT', 'text/plain', 'raw body'],
    ['POST', 'application/x-www-form-urlencoded', "a=1&b[]=2"],
    ['GET', null, ''],
];
foreach ($bodies as [$method, $type, $body]) {
    $req = "$method /i.php HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n";
    if ($type !== null) {
        $req .= "Content-Type: $type\r\nContent-Length: " . strlen($body) . "\r\n";
    }
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, $req . "\r\n" . $body);
    $out = stream_get_contents($s);
    fclose($s);
    echo substr($out, strpos($out, "\r\n\r\n") + 4);
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/i.php");
rmdir($tmpdir);
?>
--EXPECT--
["POST","{\"a\":1}","7b2261223a317d",[]]
["POST","  a b \n\n","2020612062200a0a",[]]
["PUT","raw body","72617720626f6479",[]]
["POST","a=1&b[]=2","613d3126625b5d3d32",{"a":"1","b":["2"]}]
["GET","","",[]]
