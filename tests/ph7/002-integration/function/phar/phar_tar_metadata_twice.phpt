--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A tar phar's metadata file is handed to its owner as it is read: a second one, or one cut short, is refused
--EXTENSIONS--
phar
--FILE--
<?php
$d = __DIR__ . '/phar_tar_metadata_twice.d';
@mkdir($d);
function hdr($name, $size) {
    $h = str_pad($name, 100, "\0") . str_pad("0000644", 8, "\0") . str_pad("0000000", 8, "\0")
       . str_pad("0000000", 8, "\0") . str_pad(sprintf("%011o", $size), 12, "\0")
       . str_pad(sprintf("%011o", 1700000000), 12, "\0") . str_repeat(' ', 8) . '0'
       . str_repeat("\0", 100) . "ustar\0" . "00";
    $h = str_pad($h, 512, "\0");
    $sum = 0;
    for ($i = 0; $i < 512; $i++) $sum += ord($h[$i]);
    return substr_replace($h, sprintf("%06o\0 ", $sum), 148, 8);
}
function member($name, $body) {
    return hdr($name, strlen($body)) . str_pad($body, (int)ceil(strlen($body) / 512) * 512, "\0");
}
function open($label, $tar) {
    global $d;
    static $n = 0;
    $f = "$d/t" . ++$n . ".tar";
    file_put_contents($f, $tar);
    try {
        $p = new PharData($f);
        echo "$label: opened, metadata ", var_export($p->getMetadata(), true), ", a.txt ",
            var_export(isset($p['a.txt']) ? $p['a.txt']->getMetadata() : null, true), "\n";
    } catch (Exception $e) {
        echo "$label: ", get_class($e), ': ', str_replace([$d, strtr($d, '/', '\\'), strtr($d, '\\', '/')], 'D', $e->getMessage()), "\n";
    }
}
$end = str_repeat("\0", 1024);
$m1 = serialize('one');
$m2 = serialize('two');
open('archive twice', member('.phar/.metadata.bin', $m1) . member('.phar/.metadata.bin', $m2) . member('a.txt', 'A') . $end);
open('archive empty first', member('.phar/.metadata.bin', '') . member('.phar/.metadata.bin', $m2) . member('a.txt', 'A') . $end);
open('archive once', member('.phar/.metadata.bin', $m1) . member('a.txt', 'A') . $end);
open('entry twice', member('a.txt', 'A') . member('.phar/.metadata/a.txt/.metadata.bin', $m1)
    . member('.phar/.metadata/a.txt/.metadata.bin', $m2) . $end);
open('entry before owner', member('.phar/.metadata/a.txt/.metadata.bin', $m1)
    . member('.phar/.metadata/a.txt/.metadata.bin', $m2) . member('a.txt', 'A') . $end);
open('entry once', member('a.txt', 'A') . member('.phar/.metadata/a.txt/.metadata.bin', $m2) . $end);
open('cut short', member('a.txt', 'A') . hdr('.phar/.metadata.bin', 4000) . str_repeat("\0", 512) . $end);
open('twice then corrupt', member('.phar/.metadata.bin', $m1) . member('.phar/.metadata.bin', $m2)
    . str_repeat("\xf5", 512) . $end);
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
archive twice: UnexpectedValueException: phar error: tar-based phar "D/t1.tar" has invalid metadata in magic file ".phar/.metadata.bin"
archive empty first: opened, metadata 'two', a.txt NULL
archive once: opened, metadata 'one', a.txt NULL
entry twice: UnexpectedValueException: phar error: tar-based phar "D/t4.tar" has invalid metadata in magic file ".phar/.metadata/a.txt/.metadata.bin"
entry before owner: opened, metadata NULL, a.txt NULL
entry once: opened, metadata NULL, a.txt 'two'
cut short: UnexpectedValueException: phar error: tar-based phar "D/t7.tar" has invalid metadata in magic file ".phar/.metadata.bin"
twice then corrupt: UnexpectedValueException: phar error: tar-based phar "D/t8.tar" has invalid metadata in magic file ".phar/.metadata.bin"
