--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a request with no header line still fills $_SERVER and $_GET
--DESCRIPTION--
A request line followed by the blank line alone (an HTTP/1.0 client sends no
Host) is a whole request: php reads its method, URI, query and protocol.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvnohdr_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/v.php", "<?php echo json_encode([\$_SERVER['REQUEST_METHOD'] ?? null, \$_SERVER['REQUEST_URI'] ?? null, "
    . "\$_SERVER['QUERY_STRING'] ?? null, \$_SERVER['SERVER_PROTOCOL'] ?? null, \$_GET]), \"\\n\";\n");
$port = phpt_free_port(21700, 50);
$fp = popen('"' . $phl . '" -n -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 50; $t++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($probe !== false) { fclose($probe); break; }
    usleep(100000);
}
foreach (["GET /v.php?a=1&b[]=2 HTTP/1.1", "GET /v.php?c=3 HTTP/1.0", "DELETE /v.php HTTP/1.1"] as $line) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, "$line\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    echo substr($out, strpos($out, "\r\n\r\n") + 4);
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/v.php");
rmdir($tmpdir);
?>
--EXPECT--
["GET","\/v.php?a=1&b[]=2","a=1&b[]=2","HTTP\/1.1",{"a":"1","b":["2"]}]
["GET","\/v.php?c=3","c=3","HTTP\/1.0",{"c":"3"}]
["DELETE","\/v.php",null,"HTTP\/1.1",[]]