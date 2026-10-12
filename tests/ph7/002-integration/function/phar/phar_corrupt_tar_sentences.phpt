--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a damaged tar, or no archive at all, is refused in php's words
--DESCRIPTION--
php picks the reader from the file before it parses: a zip's local header, a
first 512-byte block that checksums as tar (or a name ending in `.tar`), the
`__HALT_COMPILER();` token, and failing all three `internal corruption of phar
"<path>" (__HALT_COMPILER(); not found)` -- or `(truncated entry)` when its
1024-byte window hunt ended on a read shorter than the token. Its tar reader
then walks the file and refuses at the first thing it cannot take, naming the
file: `is a corrupted tar file (truncated)`, `(checksum mismatch of file
"<name>")`, a hard link to a name not read yet. Only a regular file's payload
is skipped, so any other record's payload is read as the next header, and
every record that is not skipped is an entry, a hard link included.
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-phartar-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
set_error_handler(function ($no, $msg) { echo "  [$no] ", rel($msg), "\n"; return true; });
function hdr($name, $size, $type = '0', $sizeField = null, $link = '') {
    $h = str_pad($name, 100, "\0") . "0000644\0" . "0000000\0" . "0000000\0";
    $h .= $sizeField ?? sprintf("%011o\0", $size);
    $h .= sprintf("%011o\0", 0) . "        " . $type . str_pad($link, 100, "\0") . "ustar\0" . "00";
    $h = str_pad($h, 512, "\0");
    $sum = array_sum(array_map('ord', str_split($h)));
    return substr_replace($h, sprintf("%06o\0 ", $sum), 148, 8);
}
$end = str_repeat("\0", 1024);
$cases = [
    'ok' => hdr('a.txt', 2) . str_pad('hi', 512, "\0") . $end,
    'unreadable size' => hdr('a.txt', 0, '0', "zz garbage!\0") . $end,
    'trailing space size' => hdr('a.txt', 0, '0', "00000000005 ") . str_pad('hello', 512, "\0") . $end,
    'K record' => hdr('././@LongLink', 5, 'K') . str_pad('tgt', 512, "\0") . hdr('a.txt', 2) . str_pad('hi', 512, "\0") . $end,
    'empty long name' => hdr('././@LongLink', 0, 'L') . hdr('a.txt', 2) . str_pad('hi', 512, "\0") . $end,
    'hard link, no target' => hdr('b.txt', 0, '1', null, 'nope.txt') . $end,
    'hard link' => hdr('a.txt', 2) . str_pad('hi', 512, "\0") . hdr('b.txt', 0, '1', null, 'a.txt') . $end,
    'pax header' => hdr('pax', 20, 'x') . str_pad('20 path=zz/long.txt', 512, "\0") . hdr('a.txt', 2) . str_pad('hi', 512, "\0") . $end,
    'pax past the end' => hdr('pax', 2000, 'x') . str_pad('x', 512, "\0"),
    'header only' => hdr('a.txt', 2),
    'no end blocks' => hdr('a.txt', 2) . str_pad('hi', 512, "\0"),
    'payload cut' => hdr('a.txt', 1000) . str_repeat('x', 600),
    'bad checksum' => substr_replace(hdr('a.txt', 2), 'Z', 0, 1) . str_pad('hi', 512, "\0") . $end,
];
foreach ($cases as $k => $b) {
    $f = "$d/" . strtr($k, ' ,', '__') . ".tar";
    file_put_contents($f, $b);
    echo "$k: ";
    try {
        $t = new PharData($f);
        $l = [];
        foreach (new RecursiveIteratorIterator($t) as $n => $v) $l[] = basename($n) . '=' . $v->getSize();
        echo "ok ", implode(' ', $l), "\n";
        unset($t);
    } catch (Throwable $e) {
        echo get_class($e), ": ", rel($e->getMessage()), "\n";
    }
}
echo "== no archive\n";
foreach ([0, 5, 17, 18, 511, 700, 1024, 1041, 1042, 2048, 3000] as $n) {
    foreach (['phar', 'zip', 'tar'] as $ext) {
        $f = "$d/s$n.$ext";
        file_put_contents($f, str_repeat('A', $n));
        $c = $ext === 'phar' ? 'Phar' : 'PharData';
        try { new $c($f); echo "$n.$ext: ok\n"; }
        catch (Throwable $e) { echo "$n.$ext: ", rel($e->getMessage()), "\n"; }
    }
}
echo "== through a url\n";
var_dump(file_get_contents("phar://$d/s5.phar/a"));
var_dump(file_get_contents("phar://$d/s3000.zip/a"));
var_dump(file_get_contents("phar://$d/payload_cut.tar/a.txt"));
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
ok: ok a.txt=2
unreadable size: ok a.txt=0
trailing space size: ok a.txt=5
K record: UnexpectedValueException: phar error: "D/K_record.tar" is a corrupted tar file (checksum mismatch of file "tgt")
empty long name: UnexpectedValueException: phar error: "D/empty_long_name.tar" is a corrupted tar file (invalid entry size)
hard link, no target: UnexpectedValueException: phar error: "D/hard_link__no_target.tar" is a corrupted tar file - hard link to non-existent file "nope.txt"
hard link: ok a.txt=2 b.txt=0
pax header: ok a.txt=2
pax past the end: UnexpectedValueException: phar error: "D/pax_past_the_end.tar" is a corrupted tar file (truncated)
header only: UnexpectedValueException: phar error: "D/header_only.tar" is a corrupted tar file (truncated)
no end blocks: ok a.txt=2
payload cut: UnexpectedValueException: phar error: "D/payload_cut.tar" is a corrupted tar file (truncated)
bad checksum: UnexpectedValueException: phar error: "D/bad_checksum.tar" is a corrupted tar file (checksum mismatch of file "Z.txt")
== no archive
0.phar: internal corruption of phar "D/s0.phar" (truncated entry)
0.zip: internal corruption of phar "D/s0.zip" (truncated entry)
0.tar: internal corruption of phar "D/s0.tar" (truncated entry)
5.phar: internal corruption of phar "D/s5.phar" (truncated entry)
5.zip: internal corruption of phar "D/s5.zip" (truncated entry)
5.tar: internal corruption of phar "D/s5.tar" (truncated entry)
17.phar: internal corruption of phar "D/s17.phar" (truncated entry)
17.zip: internal corruption of phar "D/s17.zip" (truncated entry)
17.tar: internal corruption of phar "D/s17.tar" (truncated entry)
18.phar: internal corruption of phar "D/s18.phar" (__HALT_COMPILER(); not found)
18.zip: internal corruption of phar "D/s18.zip" (__HALT_COMPILER(); not found)
18.tar: internal corruption of phar "D/s18.tar" (__HALT_COMPILER(); not found)
511.phar: internal corruption of phar "D/s511.phar" (__HALT_COMPILER(); not found)
511.zip: internal corruption of phar "D/s511.zip" (__HALT_COMPILER(); not found)
511.tar: internal corruption of phar "D/s511.tar" (__HALT_COMPILER(); not found)
700.phar: internal corruption of phar "D/s700.phar" (__HALT_COMPILER(); not found)
700.zip: internal corruption of phar "D/s700.zip" (__HALT_COMPILER(); not found)
700.tar: phar error: "D/s700.tar" is a corrupted tar file (checksum mismatch of file "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA")
1024.phar: internal corruption of phar "D/s1024.phar" (truncated entry)
1024.zip: internal corruption of phar "D/s1024.zip" (truncated entry)
1024.tar: phar error: "D/s1024.tar" is a corrupted tar file (checksum mismatch of file "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA")
1041.phar: internal corruption of phar "D/s1041.phar" (truncated entry)
1041.zip: internal corruption of phar "D/s1041.zip" (truncated entry)
1041.tar: phar error: "D/s1041.tar" is a corrupted tar file (checksum mismatch of file "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA")
1042.phar: internal corruption of phar "D/s1042.phar" (__HALT_COMPILER(); not found)
1042.zip: internal corruption of phar "D/s1042.zip" (__HALT_COMPILER(); not found)
1042.tar: phar error: "D/s1042.tar" is a corrupted tar file (checksum mismatch of file "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA")
2048.phar: internal corruption of phar "D/s2048.phar" (truncated entry)
2048.zip: internal corruption of phar "D/s2048.zip" (truncated entry)
2048.tar: phar error: "D/s2048.tar" is a corrupted tar file (checksum mismatch of file "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA")
3000.phar: internal corruption of phar "D/s3000.phar" (__HALT_COMPILER(); not found)
3000.zip: internal corruption of phar "D/s3000.zip" (__HALT_COMPILER(); not found)
3000.tar: phar error: "D/s3000.tar" is a corrupted tar file (checksum mismatch of file "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA")
== through a url
  [2] file_get_contents(phar://D/s5.phar/a): Failed to open stream: internal corruption of phar "D/s5.phar" (truncated entry)
bool(false)
  [2] file_get_contents(phar://D/s3000.zip/a): Failed to open stream: internal corruption of phar "D/s3000.zip" (__HALT_COMPILER(); not found)
bool(false)
  [2] file_get_contents(phar://D/payload_cut.tar/a.txt): Failed to open stream: phar error: "D/payload_cut.tar" is a corrupted tar file (truncated)
bool(false)
