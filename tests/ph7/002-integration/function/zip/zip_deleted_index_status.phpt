--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ZipArchive index whose entry was deleted reports ER_DELETED, not ER_INVAL
--EXTENSIONS--
zip
--FILE--
<?php
$f = __DIR__ . '/zip_deleted_index_status.zip'; @unlink($f);
$z = new ZipArchive; $z->open($f, ZipArchive::CREATE); $z->addFromString('a.txt', 'A'); $z->addFromString('b.txt', 'B'); $z->close();
$z->open($f); $z->deleteIndex(0);
$ops = ['statIndex' => fn() => $z->statIndex(0), 'getNameIndex' => fn() => $z->getNameIndex(0), 'getFromIndex' => fn() => $z->getFromIndex(0),
  'deleteIndex' => fn() => $z->deleteIndex(0), 'renameIndex' => fn() => $z->renameIndex(0, 'x'), 'setCommentIndex' => fn() => $z->setCommentIndex(0, 'c'),
  'getCommentIndex' => fn() => $z->getCommentIndex(0), 'getStreamIndex' => fn() => $z->getStreamIndex(0), 
  'getExternalAttributesIndex' => fn() => $z->getExternalAttributesIndex(0, $o, $a), 'out of range' => fn() => $z->statIndex(9)];
foreach ($ops as $l => $op) { $z->clearError(); $r = $op(); echo $l, ' ', var_export($r === false ? false : 'ok', true), ' ', $z->status, "\n"; }
$z->close(); @unlink($f);
--CLEAN--
<?php @unlink(__DIR__ . "/zip_deleted_index_status.zip"); ?>
--EXPECT--
statIndex false 23
getNameIndex false 23
getFromIndex false 23
deleteIndex false 23
renameIndex false 23
setCommentIndex false 23
getCommentIndex false 23
getStreamIndex false 23
getExternalAttributesIndex false 23
out of range false 18
