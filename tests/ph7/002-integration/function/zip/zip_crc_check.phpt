--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/zip: a member whose bytes miss its CRC fails the read that reaches its end
--SKIPIF--
<?php
/* The answers pinned here are libzip 1.7's, which is what this engine derives;
 * a php linked against a newer libzip answers that version's. */
if (!class_exists('ZipArchive')) {
    die("skip this php has no ext/zip\n");
}
if (!str_starts_with(ZipArchive::LIBZIP_VERSION, '1.7.')) {
    die("skip php here links libzip " . ZipArchive::LIBZIP_VERSION . ", not 1.7\n");
}
--FILE--
<?php
// A member whose bytes do not hash to the CRC the archive records. libzip compares
// at end of data, so a read that stops short never notices, the bytes are handed
// out before the failure, and the failure is the member's, not the archive's.
set_error_handler(function ($no, $str) {
    if (error_reporting() & $no) { echo "  [warning] $str\n"; }
    return true;
});
$p = sys_get_temp_dir() . '/zip_crc_' . getmypid() . '.zip';
$x = sys_get_temp_dir() . '/zip_crc_out_' . getmypid();
function build(string $p, int $method, string $damage): void {
    @unlink($p);
    $z = new ZipArchive();
    $z->open($p, ZipArchive::CREATE);
    $z->addFromString('a.txt', str_repeat('hello world ', 50));
    $z->setCompressionName('a.txt', $method);
    $z->addFromString('b.txt', 'fine');
    $z->close();
    $b = file_get_contents($p);
    if ($damage === 'data') {
        $b[38] = chr(ord($b[38]) ^ 1);              // the first byte of a.txt's data
    } else {
        $cd = strpos($b, "PK\x01\x02");             // a.txt's CRC, in both headers
        $b[$cd + 16] = chr(ord($b[$cd + 16]) ^ 1);
        $b[14] = chr(ord($b[14]) ^ 1);
    }
    file_put_contents($p, $b);
}
foreach (['stored' => ZipArchive::CM_STORE, 'deflated' => ZipArchive::CM_DEFLATE] as $m => $method) {
    foreach (['data', 'crc'] as $damage) {
        build($p, $method, $damage);
        echo "== $m, bad $damage\n";
        $z = new ZipArchive();
        $z->open($p);
        foreach ([0, 10, 599, 600, 601] as $len) {
            $r = $z->getFromName('a.txt', $len);
            echo " getFromName len=$len: ", $r === false ? 'false' : strlen($r), " status=", $z->status, "\n";
        }
        $r = $z->getFromIndex(0);
        echo " getFromIndex: ", $r === false ? 'false' : strlen($r), "\n";
        echo " the other member: ", $z->getFromName('b.txt'), "\n";
        $s = $z->getStream('a.txt');
        echo " fread: ", strlen(fread($s, 8192)), " feof=", var_export(feof($s), true), "\n";
        echo " fread past the end: ", var_export(fread($s, 10), true), "\n";
        fclose($s);
        $s = $z->getStream('a.txt');
        echo " fread 10: ", strlen(fread($s, 10)), "\n";
        fclose($s);
        $s = $z->getStream('a.txt');
        echo " stream_get_contents: ", strlen(stream_get_contents($s)), "\n";
        fclose($s);
        $s = $z->getStream('a.txt');
        $n = 0;
        while (($l = fgets($s)) !== false) { $n += strlen($l); }
        echo " fgets: $n\n";
        fclose($s);
        echo " file_get_contents: ", strlen(file_get_contents("zip://$p#a.txt")), "\n";
        echo " copy: ", var_export(copy("zip://$p#a.txt", "$x.copy"), true), " wrote ", filesize("$x.copy"), "\n";
        unlink("$x.copy");
        @mkdir($x);
        echo " extractTo: ", var_export($z->extractTo($x), true), " status=", $z->status, " left ", implode(',', array_diff(scandir($x), ['.', '..'])), "\n";
        foreach (glob("$x/*") as $f) { unlink($f); }
        rmdir($x);
        $z->close();
    }
}
unlink($p);
--EXPECT--
== stored, bad data
  [warning] ZipArchive::getFromName(): Cannot read entry: CRC error
 getFromName len=0: false status=0
 getFromName len=10: 10 status=0
 getFromName len=599: 599 status=0
  [warning] ZipArchive::getFromName(): Cannot read entry: CRC error
 getFromName len=600: false status=0
  [warning] ZipArchive::getFromName(): Cannot read entry: CRC error
 getFromName len=601: false status=0
  [warning] ZipArchive::getFromIndex(): Cannot read entry: CRC error
 getFromIndex: false
 the other member: fine
 fread: 600 feof=true
 fread past the end:   [warning] fread(): Zip stream error: CRC error
false
 fread 10: 10
 stream_get_contents:   [warning] stream_get_contents(): Zip stream error: CRC error
600
 fgets: 600
 file_get_contents:   [warning] file_get_contents(): Zip stream error: CRC error
600
 copy:   [warning] copy(): Zip stream error: CRC error
false wrote 600
 extractTo:   [warning] ZipArchive::extractTo(): Cannot extract "a.txt": "CRC error"
false status=0 left a.txt
== stored, bad crc
  [warning] ZipArchive::getFromName(): Cannot read entry: CRC error
 getFromName len=0: false status=0
 getFromName len=10: 10 status=0
 getFromName len=599: 599 status=0
  [warning] ZipArchive::getFromName(): Cannot read entry: CRC error
 getFromName len=600: false status=0
  [warning] ZipArchive::getFromName(): Cannot read entry: CRC error
 getFromName len=601: false status=0
  [warning] ZipArchive::getFromIndex(): Cannot read entry: CRC error
 getFromIndex: false
 the other member: fine
 fread: 600 feof=true
 fread past the end:   [warning] fread(): Zip stream error: CRC error
false
 fread 10: 10
 stream_get_contents:   [warning] stream_get_contents(): Zip stream error: CRC error
600
 fgets: 600
 file_get_contents:   [warning] file_get_contents(): Zip stream error: CRC error
600
 copy:   [warning] copy(): Zip stream error: CRC error
false wrote 600
 extractTo:   [warning] ZipArchive::extractTo(): Cannot extract "a.txt": "CRC error"
false status=0 left a.txt
== deflated, bad data
  [warning] ZipArchive::getFromName(): Cannot read entry: CRC error
 getFromName len=0: false status=0
 getFromName len=10: 10 status=0
 getFromName len=599: 599 status=0
  [warning] ZipArchive::getFromName(): Cannot read entry: CRC error
 getFromName len=600: false status=0
  [warning] ZipArchive::getFromName(): Cannot read entry: CRC error
 getFromName len=601: false status=0
  [warning] ZipArchive::getFromIndex(): Cannot read entry: CRC error
 getFromIndex: false
 the other member: fine
 fread: 600 feof=true
 fread past the end:   [warning] fread(): Zip stream error: CRC error
false
 fread 10: 10
 stream_get_contents:   [warning] stream_get_contents(): Zip stream error: CRC error
600
 fgets: 600
 file_get_contents:   [warning] file_get_contents(): Zip stream error: CRC error
600
 copy:   [warning] copy(): Zip stream error: CRC error
false wrote 600
 extractTo:   [warning] ZipArchive::extractTo(): Cannot extract "a.txt": "CRC error"
false status=0 left a.txt
== deflated, bad crc
  [warning] ZipArchive::getFromName(): Cannot read entry: CRC error
 getFromName len=0: false status=0
 getFromName len=10: 10 status=0
 getFromName len=599: 599 status=0
  [warning] ZipArchive::getFromName(): Cannot read entry: CRC error
 getFromName len=600: false status=0
  [warning] ZipArchive::getFromName(): Cannot read entry: CRC error
 getFromName len=601: false status=0
  [warning] ZipArchive::getFromIndex(): Cannot read entry: CRC error
 getFromIndex: false
 the other member: fine
 fread: 600 feof=true
 fread past the end:   [warning] fread(): Zip stream error: CRC error
false
 fread 10: 10
 stream_get_contents:   [warning] stream_get_contents(): Zip stream error: CRC error
600
 fgets: 600
 file_get_contents:   [warning] file_get_contents(): Zip stream error: CRC error
600
 copy:   [warning] copy(): Zip stream error: CRC error
false wrote 600
 extractTo:   [warning] ZipArchive::extractTo(): Cannot extract "a.txt": "CRC error"
false status=0 left a.txt
