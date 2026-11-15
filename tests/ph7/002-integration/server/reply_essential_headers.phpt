--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: every reply opens with php's essential headers
--DESCRIPTION--
php's server writes the status line in the request's own HTTP version, then
the request's Host (several joined by ", "), a Date unless the script sent
its own, and Connection: close -- for a script, a static file and an error
page alike. A script's reply carries no Content-Length of the server's (one
the script sends goes out as sent) and no Server header.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvessential_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/s.php", "<?php echo \"hi\\n\";\n");
file_put_contents("$tmpdir/l.php", "<?php header('Content-Length: 3'); echo \"hi\\n\";\n");
file_put_contents("$tmpdir/d.php", "<?php header('Date: Mon, 01 Jan 2001 00:00:00 GMT'); echo 2;\n");
file_put_contents("$tmpdir/a.txt", "x\n");
$port = phpt_free_port(21850, 50);
$fp = popen('"' . $phl . '" -n -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 50; $t++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($probe !== false) { fclose($probe); break; }
    usleep(100000);
}
$requests = [
    "GET /s.php HTTP/1.1\r\nHost: x:1\r\n",
    "GET /s.php HTTP/1.0\r\n",
    "GET /l.php HTTP/1.1\r\nHost: x\r\n",
    "GET /d.php HTTP/1.1\r\nhost: a\r\nX-A: 1\r\nHOST:  b\r\n",
    "GET /a.txt HTTP/1.0\r\nHost: y\r\n",
    "GET /nope HTTP/1.0\r\nHost: y\r\n",
];
foreach ($requests as $req) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, $req . "\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    $head = str_replace("\r\n", "\n", substr($out, 0, (int) strpos($out, "\r\n\r\n")));
    $head = preg_replace('/^Date: (?!Mon, 01 Jan 2001)[A-Z][a-z]{2}, \d\d [A-Z][a-z]{2} \d{4} \d\d:\d\d:\d\d GMT$/m', 'Date: (now)', $head);
    $head = preg_replace('#^X-Powered-By: PHP/\S+$#m', 'X-Powered-By: PHP/(version)', $head);
    echo strtok($req, "\r"), "\n", $head, "\n\n";
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
foreach (['s.php', 'l.php', 'd.php', 'a.txt'] as $f) {
    unlink("$tmpdir/$f");
}
rmdir($tmpdir);
?>
--EXPECT--
GET /s.php HTTP/1.1
HTTP/1.1 200 OK
Host: x:1
Date: (now)
Connection: close
X-Powered-By: PHP/(version)
Content-type: text/html; charset=UTF-8

GET /s.php HTTP/1.0
HTTP/1.0 200 OK
Date: (now)
Connection: close
X-Powered-By: PHP/(version)
Content-type: text/html; charset=UTF-8

GET /l.php HTTP/1.1
HTTP/1.1 200 OK
Host: x
Date: (now)
Connection: close
X-Powered-By: PHP/(version)
Content-Length: 3
Content-type: text/html; charset=UTF-8

GET /d.php HTTP/1.1
HTTP/1.1 200 OK
Host: a, b
Connection: close
X-Powered-By: PHP/(version)
Date: Mon, 01 Jan 2001 00:00:00 GMT
Content-type: text/html; charset=UTF-8

GET /a.txt HTTP/1.0
HTTP/1.0 200 OK
Host: y
Date: (now)
Connection: close
Content-Type: text/plain; charset=UTF-8
Content-Length: 2

GET /nope HTTP/1.0
HTTP/1.0 404 Not Found
Host: y
Date: (now)
Connection: close
X-Powered-By: PHP/(version)
Content-Type: text/html; charset=UTF-8
Content-Length: 605
