--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: the request method as sent, 501 for an unknown one, no body for HEAD
--DESCRIPTION--
php's server knows the methods its request parser names (WebDAV's among them)
and reports each in REQUEST_METHOD as sent. An unknown one, a different case
included, gets its 501 page; one that does not open with a capital letter
closes the connection with no reply. A HEAD reply carries no body, for a
script and a static file alike.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvmethod_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/m.php", "<?php echo 'M=', \$_SERVER['REQUEST_METHOD'], \"\\n\";\n");
file_put_contents("$tmpdir/a.txt", "static-body\n");
$port = phpt_free_port(21650, 50);
$fp = popen('"' . $phl . '" -n -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 50; $t++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($probe !== false) { fclose($probe); break; }
    usleep(100000);
}
$requests = [
    ['DELETE', '/m.php'], ['OPTIONS', '/m.php'], ['PROPFIND', '/m.php'], ['M-SEARCH', '/m.php'],
    ['UNSUBSCRIBE', '/m.php'], ['PURGE', '/m.php'], ['Patch', '/m.php'], ['GE', '/m.php'],
    ['get', '/m.php'], ['HEAD', '/m.php'], ['HEAD', '/a.txt'],
];
foreach ($requests as [$method, $path]) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, "$method $path HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    $cut = strpos($out, "\r\n\r\n");
    $status = $out === '' ? '(closed)' : strtok($out, "\r\n");
    $body = $cut === false ? '' : substr($out, $cut + 4);
    if ($method === 'PURGE') {
        echo $body, "\n";
    }
    if (strpos($body, '<title>') !== false) {
        $body = strip_tags(substr($body, strpos($body, '</style>')));
    }
    echo "$method $path: $status [", trim($body), "]\n";
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/m.php");
unlink("$tmpdir/a.txt");
rmdir($tmpdir);
?>
--EXPECT--
DELETE /m.php: HTTP/1.1 200 OK [M=DELETE]
OPTIONS /m.php: HTTP/1.1 200 OK [M=OPTIONS]
PROPFIND /m.php: HTTP/1.1 200 OK [M=PROPFIND]
M-SEARCH /m.php: HTTP/1.1 200 OK [M=M-SEARCH]
UNSUBSCRIBE /m.php: HTTP/1.1 200 OK [M=UNSUBSCRIBE]
<!doctype html><html><head><meta name="viewport" content="width=device-width, initial-scale=1"><title>501 Not Implemented</title><style>
body { background-color: #fcfcfc; color: #333333; margin: 0; padding:0; }
h1 { font-size: 1.5em; font-weight: normal; background-color: #9999cc; min-height:2em; line-height:2em; border-bottom: 1px inset black; margin: 0; }
h1, p { padding-left: 10px; }
code.url { background-color: #eeeeee; font-family:monospace; padding:0 2px;}
</style>
</head><body><h1>Not Implemented</h1><p>Request method not supported.</p></body></html>
PURGE /m.php: HTTP/1.1 501 Not Implemented [Not ImplementedRequest method not supported.]
Patch /m.php: HTTP/1.1 501 Not Implemented [Not ImplementedRequest method not supported.]
GE /m.php: HTTP/1.1 501 Not Implemented [Not ImplementedRequest method not supported.]
get /m.php: (closed) []
HEAD /m.php: HTTP/1.1 200 OK []
HEAD /a.txt: HTTP/1.1 200 OK []