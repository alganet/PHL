--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: php's 404 and 405 pages
--DESCRIPTION--
php's server answers a missing resource with its styled page naming the
request target as sent (query included, escaped once: an entity already in
it is kept), a path that leaves the document root the same way, and DELETE,
PUT or PATCH on anything but a script with 405 and an Allow header. A HEAD
request gets the headers alone, with a zero length.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srverrpage_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
mkdir("$tmpdir/sub");
file_put_contents("$tmpdir/m.php", "<?php echo 'M=', \$_SERVER['REQUEST_METHOD'], \"\\n\";\n");
file_put_contents("$tmpdir/a.txt", "static-body\n");
$port = phpt_free_port(21750, 50);
$fp = popen('"' . $phl . '" -n -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 50; $t++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($probe !== false) { fclose($probe); break; }
    usleep(100000);
}
$requests = [
    'GET /nope', 'GET /no%3Cp%22e?x=<1>', "GET /a?b=&amp;&foo;&#39;'\"", 'GET /../../etc/passwd',
    'GET /sub/', 'DELETE /a.txt', 'PUT /nope', 'DELETE /../x', 'PATCH /m.php', 'HEAD /nope',
];
foreach ($requests as $i => $line) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, "$line HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    [$head, $body] = explode("\r\n\r\n", $out, 2) + [1 => ''];
    preg_match('/^Content-Length: (\d+)/mi', $head, $len);
    preg_match('/^Allow: (.*)$/mi', $head, $allow);
    $status = strtok($head, "\r\n");
    echo $line, ': ', $status, strpos($status, ' 200 ') ? '' : ' len=' . ($len[1] ?? '-'), isset($allow[1]) ? ' allow=' . trim($allow[1]) : '', "\n";
    if ($i === 0) {
        echo $body, "\n";
    } elseif (strpos($body, '</style>') !== false) {
        echo '  ', substr($body, strpos($body, '</style>') + 9), "\n";
    } elseif ($body !== '') {
        echo '  ', $body;
    }
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/m.php");
unlink("$tmpdir/a.txt");
rmdir("$tmpdir/sub");
rmdir($tmpdir);
?>
--EXPECT--
GET /nope: HTTP/1.1 404 Not Found len=605
<!doctype html><html><head><meta name="viewport" content="width=device-width, initial-scale=1"><title>404 Not Found</title><style>
body { background-color: #fcfcfc; color: #333333; margin: 0; padding:0; }
h1 { font-size: 1.5em; font-weight: normal; background-color: #9999cc; min-height:2em; line-height:2em; border-bottom: 1px inset black; margin: 0; }
h1, p { padding-left: 10px; }
code.url { background-color: #eeeeee; font-family:monospace; padding:0 2px;}
</style>
</head><body><h1>Not Found</h1><p>The requested resource <code class="url">/nope</code> was not found on this server.</p></body></html>
GET /no%3Cp%22e?x=<1>: HTTP/1.1 404 Not Found len=623
  </head><body><h1>Not Found</h1><p>The requested resource <code class="url">/no%3Cp%22e?x=&lt;1&gt;</code> was not found on this server.</p></body></html>
GET /a?b=&amp;&foo;&#39;'": HTTP/1.1 404 Not Found len=636
  </head><body><h1>Not Found</h1><p>The requested resource <code class="url">/a?b=&amp;&amp;foo;&#39;&#039;&quot;</code> was not found on this server.</p></body></html>
GET /../../etc/passwd: HTTP/1.1 404 Not Found len=617
  </head><body><h1>Not Found</h1><p>The requested resource <code class="url">/../../etc/passwd</code> was not found on this server.</p></body></html>
GET /sub/: HTTP/1.1 404 Not Found len=605
  </head><body><h1>Not Found</h1><p>The requested resource <code class="url">/sub/</code> was not found on this server.</p></body></html>
DELETE /a.txt: HTTP/1.1 405 Method Not Allowed len=569 allow=GET, HEAD, POST
  </head><body><h1>Method Not Allowed</h1><p>Requested method not allowed.</p></body></html>
PUT /nope: HTTP/1.1 405 Method Not Allowed len=569 allow=GET, HEAD, POST
  </head><body><h1>Method Not Allowed</h1><p>Requested method not allowed.</p></body></html>
DELETE /../x: HTTP/1.1 405 Method Not Allowed len=569 allow=GET, HEAD, POST
  </head><body><h1>Method Not Allowed</h1><p>Requested method not allowed.</p></body></html>
PATCH /m.php: HTTP/1.1 200 OK
  M=PATCH
HEAD /nope: HTTP/1.1 404 Not Found len=0