--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a tar header's size field is read strictly, and first
--DESCRIPTION--
php 8.5.11 reads a tar header's twelve-byte SIZE field before anything else it
asks of the header, the checksum included, and takes only leading spaces, octal
digits, and then spaces and NULs to the end of the field. Any other byte, and any
value past 0xFFFFFE00 (whose rounding to a 512-byte block would wrap 32 bits),
refuses the archive as `(invalid entry size)` -- on every kind of record, the pax
header and the signature included. A GNU long LINK record ('K') is refused next,
before its checksum is asked. Up to 8.5.10 the field was read for what octal it
began with and the rest ignored.
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-tarsize-' . getmypid();
@mkdir($d);
function hdr($name, $sizeField, $type = '0', $badSum = false) {
    $h = str_pad($name, 100, "\0") . "0000644\0" . "0000000\0" . "0000000\0" . $sizeField;
    $h .= sprintf("%011o\0", 0) . "        " . $type . str_pad('', 100, "\0") . "ustar\0" . "00";
    $h = str_pad($h, 512, "\0");
    $sum = array_sum(array_map('ord', str_split($h))) + ($badSum ? 1 : 0);
    return substr_replace($h, sprintf("%06o\0 ", $sum), 148, 8);
}
$pay = str_pad('hello', 512, "\0");
$end = str_repeat("\0", 1024);
$size = [
    'digits, NUL' => "00000000005\0",
    'digits, space' => "00000000005 ",
    'leading spaces' => "          5\0",
    'twelve digits' => "000000000005",
    'all NUL' => str_repeat("\0", 12),
    'all spaces' => str_repeat(' ', 12),
    'garbage' => "zz garbage!\0",
    'digit then letter' => "0000000000z\0",
    'garbage after NUL' => "5\0zzzzzzzzzz",
    'space then NUL then letter' => "5 \0zzzzzzzz\0",
    'spaces and NULs mixed' => "5 \0 \0 \0 \0 \0 ",
    'digit 8' => "00000000008\0",
    'digit after space' => "  5 5      \0",
    'tab' => "\t0000000005\0",
    'sign' => "+0000000005\0",
    'base-256' => "\x80" . str_repeat("\0", 10) . "\x05",
    'NUL then digits' => "\0" . "0000000005\0",
    'largest' => sprintf("%011o\0", 0xFFFFFE00),
    'one past largest' => sprintf("%011o\0", 0xFFFFFE01),
    'past 32 bits' => "77777777777\0",
];
$cases = [];
foreach ($size as $k => $f) {
    $cases["size $k"] = hdr('a.txt', $f) . $pay . $end;
}
$cases += [
    'bad size before bad checksum' => hdr('a.txt', "zz garbage!\0", '0', true) . $pay . $end,
    'bad size on a pax header' => hdr('pax', "zz garbage!\0", 'x') . $pay . hdr('a.txt', "00000000005\0") . $pay . $end,
    'bad size on a directory' => hdr('dir/', "zz garbage!\0", '5') . $end,
    'bad size on the signature' => hdr('.phar/signature.bin', "zz garbage!\0") . $pay . $end,
    'bad size on a later header' => hdr('a.txt', "00000000005\0") . $pay . hdr('b.txt', "zz garbage!\0") . $end,
    'K record' => hdr('././@LongLink', "00000000003\0", 'K') . str_pad('tgt', 512, "\0") . $end,
    'K record, bad checksum' => hdr('././@LongLink', "00000000003\0", 'K', true) . str_pad('tgt', 512, "\0") . $end,
    'K record, bad size' => hdr('././@LongLink', "zz garbage!\0", 'K') . str_pad('tgt', 512, "\0") . $end,
    'K record after a file' => hdr('a.txt', "00000000005\0") . $pay . hdr('././@LongLink', "00000000003\0", 'K') . str_pad('tgt', 512, "\0") . $end,
];
$i = 0;
foreach ($cases as $k => $b) {
    $p = "$d/c" . $i++ . ".tar";
    file_put_contents($p, $b);
    try {
        $t = new PharData($p);
        $l = [];
        foreach ($t as $n => $e) $l[] = basename($n) . '=' . $e->getSize();
        echo "$k: ok ", implode(' ', $l), "\n";
        unset($t);
    } catch (Throwable $e) {
        echo "$k: ", preg_replace('~"[^"]*\.tar"~', 'F', $e->getMessage()), "\n";
    }
}
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
size digits, NUL: ok a.txt=5
size digits, space: ok a.txt=5
size leading spaces: ok a.txt=5
size twelve digits: ok a.txt=5
size all NUL: phar error: F is a corrupted tar file (checksum mismatch of file "hello")
size all spaces: phar error: F is a corrupted tar file (checksum mismatch of file "hello")
size garbage: phar error: F is a corrupted tar file (invalid entry size)
size digit then letter: phar error: F is a corrupted tar file (invalid entry size)
size garbage after NUL: phar error: F is a corrupted tar file (invalid entry size)
size space then NUL then letter: phar error: F is a corrupted tar file (invalid entry size)
size spaces and NULs mixed: ok a.txt=5
size digit 8: phar error: F is a corrupted tar file (invalid entry size)
size digit after space: phar error: F is a corrupted tar file (invalid entry size)
size tab: phar error: F is a corrupted tar file (invalid entry size)
size sign: phar error: F is a corrupted tar file (invalid entry size)
size base-256: phar error: F is a corrupted tar file (invalid entry size)
size NUL then digits: phar error: F is a corrupted tar file (invalid entry size)
size largest: phar error: F is a corrupted tar file (truncated)
size one past largest: phar error: F is a corrupted tar file (invalid entry size)
size past 32 bits: phar error: F is a corrupted tar file (invalid entry size)
bad size before bad checksum: phar error: F is a corrupted tar file (invalid entry size)
bad size on a pax header: phar error: F is a corrupted tar file (invalid entry size)
bad size on a directory: phar error: F is a corrupted tar file (invalid entry size)
bad size on the signature: phar error: F is a corrupted tar file (invalid entry size)
bad size on a later header: phar error: F is a corrupted tar file (invalid entry size)
K record: phar error: F is a tar file with an unsupported GNU long link entry
K record, bad checksum: phar error: F is a tar file with an unsupported GNU long link entry
K record, bad size: phar error: F is a corrupted tar file (invalid entry size)
K record after a file: phar error: F is a tar file with an unsupported GNU long link entry
