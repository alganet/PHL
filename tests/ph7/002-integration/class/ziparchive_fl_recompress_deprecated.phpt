--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ZipArchive::FL_RECOMPRESS is deprecated
--FILE--
<?php
// php 8.3 deprecated ZipArchive::FL_RECOMPRESS: #[\Deprecated(since: '8.3')].
set_error_handler(function ($no, $msg) { echo "E$no: $msg\n"; return true; });
var_dump(ZipArchive::FL_RECOMPRESS);
var_dump(constant('ZipArchive::FL_RECOMPRESS'));
$k = new ReflectionClassConstant('ZipArchive', 'FL_RECOMPRESS');
var_dump($k->isDeprecated(), $k->getValue());
foreach ($k->getAttributes() as $a) {
    var_dump($a->getName(), $a->getArguments(), $a->getTarget(), $a->newInstance()->since);
}
echo $k;
var_dump((new ReflectionClassConstant('ZipArchive', 'FL_NOCASE'))->isDeprecated());
var_dump(ZipArchive::FL_NOCASE);
class MyZip extends ZipArchive {}
var_dump(MyZip::FL_RECOMPRESS);
var_dump(isset((new ReflectionClass('ZipArchive'))->getConstants()['FL_RECOMPRESS']));
// a user subclass's own deprecated constant is still a USER deprecation
class MyZip2 extends ZipArchive { #[\Deprecated(since: '2.0')] const MINE = 1; }
var_dump(MyZip2::MINE);
--EXPECT--
E8192: Constant ZipArchive::FL_RECOMPRESS is deprecated since 8.3
int(16)
E8192: Constant ZipArchive::FL_RECOMPRESS is deprecated since 8.3
int(16)
bool(true)
int(16)
string(10) "Deprecated"
array(1) {
  ["since"]=>
  string(3) "8.3"
}
int(16)
string(3) "8.3"
Constant [ public int FL_RECOMPRESS ] { 16 }
bool(false)
int(1)
E8192: Constant ZipArchive::FL_RECOMPRESS is deprecated since 8.3
int(16)
bool(true)
E16384: Constant MyZip2::MINE is deprecated since 2.0
int(1)
