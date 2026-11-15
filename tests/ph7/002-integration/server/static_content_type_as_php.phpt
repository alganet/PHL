--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a static file's Content-Type is php's
--DESCRIPTION--
php's server types a static file by what follows the last dot of its path
(any case), names the charset of a text type, and sends no Content-Type for
a file its map has no type for -- no extension, an empty one, or one after
a dot in a directory name.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvctype_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
mkdir("$tmpdir/d.css");
$files = ['f.html', 'f.css', 'f.js', 'f.txt', 'f.ico', 'f.png', 'F.HTML', 'f.zzz', 'noext', 'f.', '.txt', 'd.css/plain'];
foreach ($files as $f) {
    file_put_contents("$tmpdir/$f", "x\n");
}
$port = phpt_free_port(21800, 50);
$fp = popen('"' . $phl . '" -n -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 50; $t++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($probe !== false) { fclose($probe); break; }
    usleep(100000);
}
foreach (array_merge($files, ['f.txt?x=1.png']) as $f) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, "GET /$f HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    $head = substr($out, 0, (int) strpos($out, "\r\n\r\n"));
    echo "/$f: ", strtok($head, "\r\n"), ' [', preg_match('/^Content-Type: (.*)$/mi', $head, $m) ? trim($m[1]) : '-', "]\n";
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
foreach ($files as $f) {
    unlink("$tmpdir/$f");
}
rmdir("$tmpdir/d.css");
rmdir($tmpdir);
?>
--EXPECT--
/f.html: HTTP/1.1 200 OK [text/html; charset=UTF-8]
/f.css: HTTP/1.1 200 OK [text/css; charset=UTF-8]
/f.js: HTTP/1.1 200 OK [application/javascript]
/f.txt: HTTP/1.1 200 OK [text/plain; charset=UTF-8]
/f.ico: HTTP/1.1 200 OK [image/vnd.microsoft.icon]
/f.png: HTTP/1.1 200 OK [image/png]
/F.HTML: HTTP/1.1 200 OK [text/html; charset=UTF-8]
/f.zzz: HTTP/1.1 200 OK [-]
/noext: HTTP/1.1 200 OK [-]
/f.: HTTP/1.1 200 OK [-]
/.txt: HTTP/1.1 200 OK [text/plain; charset=UTF-8]
/d.css/plain: HTTP/1.1 200 OK [-]
/f.txt?x=1.png: HTTP/1.1 200 OK [text/plain; charset=UTF-8]