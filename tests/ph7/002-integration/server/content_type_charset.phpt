--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: php's Content-type, its charset and its default
--DESCRIPTION--
A Content-Type header whose type starts with "text/" (case counts) and names
no "charset=" gets default_charset's, and is then spelled "Content-type".
Any other is kept as written. A response whose script set none gets
default_mimetype, with "; charset=" default_charset for a text/ type, and
no default at all once the script set one, even if it removed it again.
default_charset empty adds nothing. Each ini case has a script of its own.
--SKIPIF--
<?php
$fp = popen("curl --version 2>/dev/null", "r");
$out = fgets($fp);
fclose($fp);
if (strlen($out) == 0) { echo "skip curl not available"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvctype_' . getmypid();
require __DIR__ . '/free_port.inc';
$port = phpt_free_port(19600);
mkdir($tmpdir);
$list = 'echo json_encode(array_values(array_filter(headers_list(), fn($h) => stripos($h, "X-Powered-By") !== 0))), "\n";';
$scripts = [
    'none' => '',
    'plain' => 'header("Content-Type: text/plain");',
    'lower' => 'header("content-type:text/css");',
    'has' => 'header("Content-Type: text/plain; charset=latin1");',
    'upper' => 'header("Content-Type: TEXT/plain");',
    'json' => 'header("Content-Type: application/json");',
    'removed' => 'header("Content-Type: text/plain"); header_remove("Content-Type");',
    'capital' => 'header("Content-Type: text/plain;Charset=x");',
    'nocharset' => 'ini_set("default_charset", ""); header("Content-Type: text/plain");',
    'latin' => 'ini_set("default_charset", "iso-8859-1");',
    'xml' => 'ini_set("default_mimetype", "text/xml");',
    'thing' => 'ini_set("default_mimetype", "application/x-thing");',
];
foreach ($scripts as $name => $code) {
    file_put_contents("$tmpdir/$name.php", "<?php $code $list");
}

$fp = popen('"' . $phl . '" -S localhost:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);

foreach (array_keys($scripts) as $name) {
    $s = fsockopen('localhost', $port, $errno, $errstr, 5);
    fwrite($s, "GET /$name.php HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    [$head, $body] = explode("\r\n\r\n", $out, 2) + [1 => ''];
    $type = '-';
    foreach (explode("\r\n", $head) as $l) {
        if (stripos($l, 'Content-Type:') === 0) $type = $l;
    }
    echo "$name: $type | ", trim($body), "\n";
}

popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
foreach (array_keys($scripts) as $name) unlink("$tmpdir/$name.php");
rmdir($tmpdir);
?>
--EXPECT--
none: Content-type: text/html; charset=UTF-8 | []
plain: Content-type: text/plain;charset=UTF-8 | ["Content-type: text\/plain;charset=UTF-8"]
lower: Content-type: text/css;charset=UTF-8 | ["Content-type: text\/css;charset=UTF-8"]
has: Content-Type: text/plain; charset=latin1 | ["Content-Type: text\/plain; charset=latin1"]
upper: Content-Type: TEXT/plain | ["Content-Type: TEXT\/plain"]
json: Content-Type: application/json | ["Content-Type: application\/json"]
removed: - | []
capital: Content-type: text/plain;Charset=x;charset=UTF-8 | ["Content-type: text\/plain;Charset=x;charset=UTF-8"]
nocharset: Content-Type: text/plain | ["Content-Type: text\/plain"]
latin: Content-type: text/html; charset=iso-8859-1 | []
xml: Content-type: text/xml; charset=UTF-8 | []
thing: Content-type: application/x-thing | []
