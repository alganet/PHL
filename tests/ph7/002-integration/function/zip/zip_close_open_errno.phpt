--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ZipArchive::close() names the system error behind a source it cannot open
--EXTENSIONS--
zip
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$archive = __DIR__ . '/zip_close_open_errno.zip';
$source = __DIR__ . '/zip_close_open_errno.txt';
touch($source);
$zip = new ZipArchive();
$zip->open($archive, ZipArchive::CREATE);
$zip->addFile($source, 'gone.txt');
unlink($source);
var_dump($zip->close());
var_dump($zip->status === ZipArchive::ER_OPEN, $zip->statusSys > 0, $zip->getStatusString());
?>
--CLEAN--
<?php @unlink(__DIR__ . "/zip_close_open_errno.zip"); @unlink(__DIR__ . "/zip_close_open_errno.txt"); ?>
--EXPECTF--

Warning: ZipArchive::close(): Can't open file: No such file or directory in %s on line 9
bool(false)
bool(true)
bool(true)
string(42) "Can't open file: No such file or directory"
