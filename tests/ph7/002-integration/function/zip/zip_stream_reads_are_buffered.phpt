--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/zip: a member stream reads one buffered chunk at a time
--SKIPIF--
<?php
if (!class_exists('ZipArchive')) {
    die("skip this php has no ext/zip\n");
}
--FILE--
<?php
// A member stream reads through php's buffer: each fread() fills at most one
// chunk and returns, and a fill that comes back short is end of file, so a read
// that takes exactly a short member already leaves feof() true. The surplus of
// a fill is served to the next read, and ftell() counts only what was taken.
$f = sys_get_temp_dir() . '/phl_zip_buffered_' . getmypid() . '.zip';
$body = '';
for ($i = 0; $i < 1500; $i++) { $body .= "line $i\n"; }
$z = new ZipArchive;
$z->open($f, ZipArchive::CREATE | ZipArchive::OVERWRITE);
$z->addFromString('short', str_repeat('a', 600));
$z->addFromString('chunk', str_repeat('b', 8192));
$z->addFromString('t', $body);
$z->close();
$z = new ZipArchive;
$z->open($f);
foreach (['short' => 600, 'chunk' => 8192] as $m => $n) {
    $s = $z->getStream($m);
    var_dump(strlen(fread($s, $n)), feof($s), strlen(fread($s, 1)), feof($s));
    fclose($s);
}
$s = $z->getStream('t');
$a = fread($s, 100); var_dump(strlen($a), ftell($s), feof($s));
$l = fgets($s); var_dump($l, ftell($s));
$b = fread($s, 20000); var_dump(strlen($b), ftell($s));
$c = stream_get_contents($s); var_dump(strlen($c), feof($s), $a . $l . $b . $c === $body);
fclose($s);
$s = $z->getStream('t');
stream_set_chunk_size($s, 1000);
$d = fread($s, 5000); var_dump(strlen($d), ftell($s), fgetc($s), ftell($s));
fclose($s);
$z->close();
unlink($f);
--EXPECT--
int(600)
bool(true)
int(0)
bool(true)
int(8192)
bool(false)
int(0)
bool(true)
int(100)
int(100)
bool(false)
string(2) "3
"
int(102)
int(13788)
int(13890)
int(0)
bool(true)
bool(true)
int(1000)
int(1000)
string(1) "e"
int(1001)
