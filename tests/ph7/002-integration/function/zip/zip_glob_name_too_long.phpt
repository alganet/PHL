--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
addGlob() refuses an entry name add_path makes longer than MAXPATHLEN
--EXTENSIONS--
zip
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$dir = __DIR__ . '/zip_glob_name_too_long.d';
@mkdir($dir);
file_put_contents("$dir/a.txt", 'a');
$archive = "$dir/out.zip";
@unlink($archive);
$zip = new ZipArchive();
$zip->open($archive, ZipArchive::CREATE);
var_dump($zip->addGlob("$dir/*.txt", 0, ['add_path' => str_repeat('p', PHP_MAXPATHLEN - 2), 'remove_all_path' => true]));
var_dump($zip->numFiles);
var_dump(count($zip->addGlob("$dir/*.txt", 0, ['add_path' => 'short/', 'remove_all_path' => true])));
var_dump($zip->getNameIndex(0));
$zip->close();
?>
--CLEAN--
<?php $d = __DIR__ . "/zip_glob_name_too_long.d"; @unlink("$d/out.zip"); @unlink("$d/a.txt"); @rmdir($d); ?>
--EXPECTF--

Warning: ZipArchive::addGlob(): Entry name too long (max: %d, %d given) in %s on line 9
bool(false)
int(0)
int(1)
string(11) "short/a.txt"
