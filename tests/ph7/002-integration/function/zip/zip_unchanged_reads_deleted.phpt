--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ZipArchive reads a deleted entry by FL_UNCHANGED, as the archive on disk holds it
--EXTENSIONS--
zip
--FILE--
<?php
$file = __DIR__ . '/zip_unchanged_reads_deleted.zip';
@unlink($file);
$zip = new ZipArchive();
$zip->open($file, ZipArchive::CREATE);
$zip->addFromString('gone.txt', 'was here');
$zip->addFromString('moved.txt', 'moved data');
$zip->close();

$zip->open($file);
$zip->deleteName('gone.txt');
$zip->renameName('moved.txt', 'renamed.txt');
$zip->addFromString('fresh.txt', 'new');
foreach (['gone.txt', 'moved.txt', 'renamed.txt', 'fresh.txt'] as $name) {
    printf("%-11s locate %-5s / %-5s  read %-12s / %s\n", $name,
        var_export($zip->locateName($name), true),
        var_export($zip->locateName($name, ZipArchive::FL_UNCHANGED), true),
        var_export($zip->getFromName($name), true),
        var_export($zip->getFromName($name, 0, ZipArchive::FL_UNCHANGED), true));
}
var_dump($zip->getFromIndex(0, 0, ZipArchive::FL_UNCHANGED), $zip->getFromIndex(0, 3, ZipArchive::FL_UNCHANGED));
var_dump($zip->getFromIndex(2, 0, ZipArchive::FL_UNCHANGED));
$zip->close();
@unlink($file);
?>
--CLEAN--
<?php @unlink(__DIR__ . "/zip_unchanged_reads_deleted.zip"); ?>
--EXPECT--
gone.txt    locate false / 0      read false        / 'was here'
moved.txt   locate false / 1      read false        / 'moved data'
renamed.txt locate 1     / false  read 'moved data' / false
fresh.txt   locate 2     / false  read false        / false
string(8) "was here"
string(3) "was"
bool(false)
