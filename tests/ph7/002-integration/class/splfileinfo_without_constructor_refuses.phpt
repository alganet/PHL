--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An SplFileInfo whose constructor never ran refuses every accessor that needs its name
--FILE--
<?php
class Bare extends SplFileInfo { public function __construct() {} }
$x = new Bare;
foreach (['getFilename', 'getBasename', 'getExtension', 'getFileInfo', 'getLinkTarget', 'openFile',
          'getSize', 'getMTime', 'getType', 'getPerms', 'isDir', 'isFile', 'isLink', 'isReadable'] as $m) {
    try {
        var_dump($x->$m());
    } catch (Throwable $e) {
        echo $m, ': ', get_class($e), ': ', $e->getMessage(), "\n";
    }
}
var_dump($x->getPath(), $x->getPathname(), (string)$x);
var_dump($x);
$e = new SplFileInfo('');
var_dump($e->getFilename(), $e->isFile());
var_dump($e);
--EXPECT--
getFilename: Error: Object not initialized
getBasename: Error: Object not initialized
getExtension: Error: Object not initialized
getFileInfo: Error: Object not initialized
getLinkTarget: Error: Object not initialized
openFile: Error: Object not initialized
getSize: Error: Object not initialized
getMTime: Error: Object not initialized
getType: Error: Object not initialized
getPerms: Error: Object not initialized
isDir: Error: Object not initialized
isFile: Error: Object not initialized
isLink: Error: Object not initialized
isReadable: Error: Object not initialized
string(0) ""
string(0) ""
string(0) ""
object(Bare)#1 (1) {
  ["pathName":"SplFileInfo":private]=>
  string(0) ""
}
string(0) ""
bool(false)
object(SplFileInfo)#2 (2) {
  ["pathName":"SplFileInfo":private]=>
  string(0) ""
  ["fileName":"SplFileInfo":private]=>
  string(0) ""
}
