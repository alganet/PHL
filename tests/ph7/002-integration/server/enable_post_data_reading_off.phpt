--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: enable_post_data_reading=0 leaves a POST body unread for php://input or request_parse_body()
--DESCRIPTION--
php reads a POST body that names its type as the request starts, into $_POST.
With enable_post_data_reading off it does not: $_POST and $_REQUEST stay
empty, and the body waits -- request_parse_body() parses it (php://input can
still read it after), while php://input read first takes it (a later
request_parse_body() finds nothing). A multipart body, which the upload
parser would have taken, is php://input's like any other. The directive was
unknown here and the body was always read at startup.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$phl = realpath($phl) ?: $phl;
$tmpdir = sys_get_temp_dir() . '/phl_srvpost_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/index.php", <<<'PHP'
<?php
$r = [ini_get('enable_post_data_reading'), $_POST, $_REQUEST];
if (($_GET['o'] ?? '') === 'parse') {
    $r[] = request_parse_body();
    $r[] = file_get_contents('php://input');
} else {
    $r[] = file_get_contents('php://input');
    $r[] = request_parse_body();
}
echo json_encode($r), "\n";
PHP);

$form = "a=1&b=2";
$multi = "--XX\r\nContent-Disposition: form-data; name=\"a\"\r\n\r\n1\r\n--XX--\r\n";
$requests = [
    ['/?o=parse', 'application/x-www-form-urlencoded', $form],
    ['/?o=input', 'application/x-www-form-urlencoded', $form],
    ['/?o=input', 'multipart/form-data; boundary=XX', $multi],
];
foreach (['-d enable_post_data_reading=0', ''] as $opts) {
    echo "== ", $opts === '' ? '(reading on)' : $opts, "\n";
    $port = phpt_free_port(21050);
    $fp = popen('"' . $phl . '" -n ' . $opts . ' -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
    $pid = trim(fgets($fp));
    fclose($fp);
    foreach ($opts === '' ? array_slice($requests, 0, 2) : $requests as [$uri, $type, $body]) {
        for ($try = 0; $try < 50; $try++) {
            $s = @fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
            if ($s) {
                break;
            }
            usleep(100000);
        }
        fwrite($s, "POST $uri HTTP/1.1\r\nHost: localhost\r\nContent-Type: $type\r\nContent-Length: " . strlen($body)
            . "\r\nConnection: close\r\n\r\n$body");
        $out = stream_get_contents($s);
        fclose($s);
        echo $uri, ' ', strtok($type, ';'), ' ', trim(substr($out, strpos($out, "\r\n\r\n") + 4)), "\n";
    }
    popen('kill ' . $pid . ' 2>/dev/null', 'r');
    usleep(300000);
}
unlink("$tmpdir/index.php");
rmdir($tmpdir);
?>
--EXPECT--
== -d enable_post_data_reading=0
/?o=parse application/x-www-form-urlencoded ["0",[],{"o":"parse"},[{"a":"1","b":"2"},[]],"a=1&b=2"]
/?o=input application/x-www-form-urlencoded ["0",[],{"o":"input"},"a=1&b=2",[[],[]]]
/?o=input multipart/form-data ["0",[],{"o":"input"},"--XX\r\nContent-Disposition: form-data; name=\"a\"\r\n\r\n1\r\n--XX--\r\n",[[],[]]]
== (reading on)
/?o=parse application/x-www-form-urlencoded ["1",{"a":"1","b":"2"},{"o":"parse","a":"1","b":"2"},[[],[]],""]
/?o=input application/x-www-form-urlencoded ["1",{"a":"1","b":"2"},{"o":"input","a":"1","b":"2"},"a=1&b=2",[[],[]]]