--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PharData does not declare Phar's compression and signature constants
--DESCRIPTION--
Phar::GZ, Phar::TAR, Phar::SHA256 and the rest are Phar's alone: php's
PharData declares no constants of its own, so PharData::GZ is an undefined
constant and its reflection lists only what RecursiveDirectoryIterator's
ancestor FilesystemIterator gives it. Here PharData carried all sixteen of
Phar's.
--SKIPIF--
<?php if (!class_exists('PharData')) { echo 'skip needs phar'; } ?>
--FILE--
<?php
try { var_dump(PharData::GZ); } catch (Error $e) { echo $e->getMessage(), "\n"; }
var_dump(defined('PharData::TAR'), defined('Phar::TAR'), Phar::GZ);
$r = new ReflectionClass('PharData');
echo get_parent_class('PharData'), ': ', count($r->getConstants()), "\n";
foreach ($r->getReflectionConstants() as $k) { echo $k->name, '@', $k->getDeclaringClass()->name, ' '; }
echo "\n";
--EXPECT--
Undefined constant PharData::GZ
bool(false)
bool(true)
int(4096)
RecursiveDirectoryIterator: 12
CURRENT_MODE_MASK@FilesystemIterator CURRENT_AS_PATHNAME@FilesystemIterator CURRENT_AS_FILEINFO@FilesystemIterator CURRENT_AS_SELF@FilesystemIterator KEY_MODE_MASK@FilesystemIterator KEY_AS_PATHNAME@FilesystemIterator FOLLOW_SYMLINKS@FilesystemIterator KEY_AS_FILENAME@FilesystemIterator NEW_CURRENT_AND_KEY@FilesystemIterator OTHER_MODE_MASK@FilesystemIterator SKIP_DOTS@FilesystemIterator UNIX_PATHS@FilesystemIterator 
