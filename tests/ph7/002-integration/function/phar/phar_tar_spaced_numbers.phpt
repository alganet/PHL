--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A tar header's octal fields may sit behind leading spaces: the checksum still identifies a tar not named .tar, and mode and mtime read whole
--EXTENSIONS--
phar
zlib
--FILE--
<?php
$d = __DIR__ . '/phar_tar_spaced_numbers.d';
@mkdir($d);
// octal fields written the way old tar writers did: right-aligned behind spaces
function hdr($name, $size, $mode, $mtime) {
    $h = str_pad($name, 100, "\0") . sprintf("%7o ", $mode) . str_pad("0000000", 8, "\0")
       . str_pad("0000000", 8, "\0") . sprintf("%11o ", $size) . sprintf("%11o ", $mtime)
       . str_repeat(' ', 8) . '0' . str_repeat("\0", 100) . "ustar\0" . "00";
    $h = str_pad($h, 512, "\0");
    $sum = 0;
    for ($i = 0; $i < 512; $i++) $sum += ord($h[$i]);
    return substr_replace($h, sprintf("%7o", $sum) . "\0", 148, 8);
}
$body = 'hello';
$tar = hdr('a.txt', strlen($body), 0640, 1600000000) . str_pad($body, 512, "\0") . str_repeat("\0", 1024);
echo substr($tar, 148, 8) === sprintf("%7o", array_sum(array_map('ord', str_split(substr_replace(substr($tar, 0, 512), str_repeat(' ', 8), 148, 8))))) . "\0" ? "spaced checksum\n" : "?\n";
foreach (['plain.data' => $tar, 'zipped.tgz' => gzencode($tar)] as $name => $bytes) {
    file_put_contents("$d/$name", $bytes);
    try {
        $p = new PharData("$d/$name");
        $e = $p['a.txt'];
        printf("%s: %d entry, %s, perms %o, mtime %d\n", $name, count($p), $e->getContent(), $e->getPerms() & 0777, $e->getMTime());
    } catch (Exception $ex) {
        echo "$name: ", get_class($ex), ': ', str_replace($d, 'D', $ex->getMessage()), "\n";
    }
    unset($p, $e);
}
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
spaced checksum
plain.data: 1 entry, hello, perms 640, mtime 1600000000
zipped.tgz: 1 entry, hello, perms 640, mtime 1600000000
