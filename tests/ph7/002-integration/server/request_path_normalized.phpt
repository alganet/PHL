--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: the path a request resolves is php's
--DESCRIPTION--
php's server resolves the path part of the target alone: an absolute URL's
scheme, host and port are dropped, a fragment ends it (a `?` past the `#`
is no query), it is raw-URL-decoded (`+` stays), its slashes collapse and
its `.` and `..` segments resolve, never above the root. A decoded NUL in a
path that reaches a file gets the 400 page; an absolute URL with no path is
not found. REQUEST_URI keeps the target as sent.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvpath_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
mkdir("$tmpdir/sub");
file_put_contents("$tmpdir/s.php", "<?php echo json_encode([\$_SERVER['REQUEST_URI'], \$_SERVER['SCRIPT_NAME'], \$_SERVER['PHP_SELF'], "
    . "\$_SERVER['QUERY_STRING'] ?? null, \$_SERVER['PATH_INFO'] ?? null, \$_GET]);\n");
file_put_contents("$tmpdir/a.txt", "static\n");
$port = phpt_free_port(21950, 50);
$fp = popen('"' . $phl . '" -n -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 50; $t++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($probe !== false) { fclose($probe); break; }
    usleep(100000);
}
$lines = [
    'GET /s.php#frag', 'GET /s.php?a=1#frag', 'GET /s.php#f?b=2', 'GET /s.php?a#?b',
    'GET http://h:80/s.php?q=1', 'GET http://h/s.php/extra#x', 'GET HTTP://H/s.php', 'GET a:bcd/s.php', 'GET http://h:80',
    'GET /s.php/p%20i?x', 'GET /s%2ephp', 'GET /s.php+a', 'GET /s.php/%41%zz',
    'GET //s.php', 'GET /./s.php/./x/../y', 'GET /sub/../s.php', 'GET /../a.txt', 'GET /%2e%2e/a.txt', 'GET /x/..', 'GET /a.txt%2f',
    'GET /s.php%00x', 'GET /a.txt%00', 'GET /nope%00/s.php', 'DELETE /a.txt%00',
];
foreach ($lines as $line) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, "$line HTTP/1.1\r\nHost: localhost\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    [$head, $body] = explode("\r\n\r\n", $out, 2) + [1 => ''];
    if (preg_match('#<h1>(.*?)</h1>#', $body, $m)) {
        $body = "($m[1] page)";
    }
    echo $line, ': ', strtok($head, "\r\n"), ' ', trim($body), "\n";
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/s.php");
unlink("$tmpdir/a.txt");
rmdir("$tmpdir/sub");
rmdir($tmpdir);
?>
--EXPECT--
GET /s.php#frag: HTTP/1.1 200 OK ["\/s.php#frag","\/s.php","\/s.php",null,null,[]]
GET /s.php?a=1#frag: HTTP/1.1 200 OK ["\/s.php?a=1#frag","\/s.php","\/s.php","a=1",null,{"a":"1"}]
GET /s.php#f?b=2: HTTP/1.1 200 OK ["\/s.php#f?b=2","\/s.php","\/s.php",null,null,[]]
GET /s.php?a#?b: HTTP/1.1 200 OK ["\/s.php?a#?b","\/s.php","\/s.php","a",null,{"a":""}]
GET http://h:80/s.php?q=1: HTTP/1.1 200 OK ["http:\/\/h:80\/s.php?q=1","\/s.php","\/s.php","q=1",null,{"q":"1"}]
GET http://h/s.php/extra#x: HTTP/1.1 200 OK ["http:\/\/h\/s.php\/extra#x","\/s.php","\/s.php\/extra",null,"\/extra",[]]
GET HTTP://H/s.php: HTTP/1.1 200 OK ["HTTP:\/\/H\/s.php","\/s.php","\/s.php",null,null,[]]
GET a:bcd/s.php: HTTP/1.1 200 OK ["a:bcd\/s.php","\/s.php","\/s.php",null,null,[]]
GET http://h:80: HTTP/1.1 404 Not Found (Not Found page)
GET /s.php/p%20i?x: HTTP/1.1 200 OK ["\/s.php\/p%20i?x","\/s.php","\/s.php\/p i","x","\/p i",{"x":""}]
GET /s%2ephp: HTTP/1.1 200 OK ["\/s%2ephp","\/s.php","\/s.php",null,null,[]]
GET /s.php+a: HTTP/1.1 404 Not Found (Not Found page)
GET /s.php/%41%zz: HTTP/1.1 200 OK ["\/s.php\/%41%zz","\/s.php","\/s.php\/A%zz",null,"\/A%zz",[]]
GET //s.php: HTTP/1.1 200 OK ["\/\/s.php","\/s.php","\/s.php",null,null,[]]
GET /./s.php/./x/../y: HTTP/1.1 200 OK ["\/.\/s.php\/.\/x\/..\/y","\/s.php","\/s.php\/y",null,"\/y",[]]
GET /sub/../s.php: HTTP/1.1 200 OK ["\/sub\/..\/s.php","\/s.php","\/s.php",null,null,[]]
GET /../a.txt: HTTP/1.1 200 OK static
GET /%2e%2e/a.txt: HTTP/1.1 200 OK static
GET /x/..: HTTP/1.1 404 Not Found (Not Found page)
GET /a.txt%2f: HTTP/1.1 200 OK static
GET /s.php%00x: HTTP/1.1 400 Bad Request (Bad Request page)
GET /a.txt%00: HTTP/1.1 400 Bad Request (Bad Request page)
GET /nope%00/s.php: HTTP/1.1 404 Not Found (Not Found page)
DELETE /a.txt%00: HTTP/1.1 405 Method Not Allowed (Method Not Allowed page)