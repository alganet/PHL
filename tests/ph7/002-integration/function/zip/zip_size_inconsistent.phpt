--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Reading a zip entry shorter than its central directory size is "Zip archive inconsistent"
--EXTENSIONS--
zip
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$file = __DIR__ . '/zip_size_inconsistent.zip';
@unlink($file);
$zip = new ZipArchive();
$zip->open($file, ZipArchive::CREATE | ZipArchive::OVERWRITE);
$zip->addFromString('short.txt', str_repeat('A', 10));
$zip->setCompressionName('short.txt', ZipArchive::CM_STORE);
$zip->addFromString('fine.txt', 'fine');
$zip->close();

// the central directory now claims 20 bytes for an entry that holds 10
$raw = file_get_contents($file);
$at = strpos($raw, "PK\x01\x02");
$size = unpack('V', substr($raw, $at + 24, 4))[1];
file_put_contents($file, substr_replace($raw, pack('V', $size + 10), $at + 24, 4));

$zip = new ZipArchive();
$zip->open($file);
var_dump($zip->getFromName('short.txt'));
var_dump($zip->getFromIndex(0, 15));
var_dump($zip->getFromName('short.txt', 4));
var_dump($zip->getFromName('fine.txt'), $zip->status);
$zip->close();
@unlink($file);
?>
--CLEAN--
<?php @unlink(__DIR__ . "/zip_size_inconsistent.zip"); ?>
--EXPECTF--

Warning: ZipArchive::getFromName(): Cannot read entry: Zip archive inconsistent in %s on line 19
bool(false)

Warning: ZipArchive::getFromIndex(): Cannot read entry: Zip archive inconsistent in %s on line 20
bool(false)
string(4) "AAAA"
string(4) "fine"
int(0)
