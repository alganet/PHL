--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PharFileInfo inherits SplFileInfo's stat methods
--SKIPIF--
<?php if (!class_exists('Phar')) die('skip phar'); ?>
--INI--
phar.readonly=0
--FILE--
<?php
// PharFileInfo declares none of SplFileInfo's stat methods: getSize(), isDir() and
// isFile() are inherited, and answer for an entry, an empty directory and a
// directory its entries only imply.
$r = new ReflectionClass('PharFileInfo');
foreach (['getSize', 'isDir', 'isFile'] as $n) {
    echo $n, ' ', $r->getMethod($n)->getDeclaringClass()->getName(), "\n";
}
$fn = sys_get_temp_dir() . '/phl_pfi_' . getmypid() . '.phar';
@unlink($fn);
$p = new Phar($fn);
$p['d/x.txt'] = 'hi';
$p['a.txt'] = 'hello';
$p->addEmptyDir('e');
foreach (['a.txt', 'd', 'e', 'd/x.txt'] as $n) {
    $f = $p[$n];
    echo $n, ' ', json_encode([$f->isDir(), $f->isFile(), $f->getSize()]), "\n";
}
unset($p, $f);
Phar::unlinkArchive($fn);
--EXPECT--
getSize SplFileInfo
isDir SplFileInfo
isFile SplFileInfo
a.txt [false,true,5]
d [true,false,0]
e [true,false,0]
d/x.txt [false,true,2]
