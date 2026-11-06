--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ZipArchive refuses a comment longer than the 16-bit field holds
--EXTENSIONS--
zip
--FILE--
<?php
$file = __DIR__ . '/zip_comment_length_limit.zip';
@unlink($file);
$zip = new ZipArchive();
$zip->open($file, ZipArchive::CREATE);
$zip->addFromString('a.txt', 'a');

$limit = str_repeat('c', 0xffff);
$over = $limit . 'c';
$calls = [
    'archive at limit' => fn() => $zip->setArchiveComment($limit),
    'archive over'     => fn() => $zip->setArchiveComment($over),
    'index over'       => fn() => $zip->setCommentIndex(0, $over),
    'name over'        => fn() => $zip->setCommentName('a.txt', $over),
    'missing name over' => fn() => $zip->setCommentName('nope.txt', $over),
    'empty name over'  => fn() => $zip->setCommentName('', $over),
];
foreach ($calls as $label => $call) {
    try {
        $result = var_export($call(), true);
        echo $label, ': ', $result, "\n";
    } catch (ValueError $e) {
        echo $label, ': ', $e->getMessage(), "\n";
    }
}
$zip->close();
@unlink($file);
?>
--CLEAN--
<?php @unlink(__DIR__ . "/zip_comment_length_limit.zip"); ?>
--EXPECT--
archive at limit: true
archive over: ZipArchive::setArchiveComment(): Argument #1 ($comment) must be less than 65535 bytes
index over: ZipArchive::setCommentIndex(): Argument #2 ($comment) must be less than 65535 bytes
name over: ZipArchive::setCommentName(): Argument #2 ($comment) must be less than 65535 bytes
missing name over: ZipArchive::setCommentName(): Argument #2 ($comment) must be less than 65535 bytes
empty name over: ZipArchive::setCommentName(): Argument #1 ($name) must not be empty
