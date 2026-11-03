--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
serialize(): an object whose Serializable::serialize() returns null is N; every time it appears
--INI--
error_reporting=E_ALL & ~E_DEPRECATED
--FILE--
<?php
/* When a Serializable's serialize() answers null, php writes N; and marks the
 * object's var-hash entry -1, so every later occurrence -- a second element,
 * a reference -- is written N; again, still counted as a value. This engine
 * wrote r:N back to an object that was never written, which unserialize()
 * then could not resolve. A __sleep() that answers no array writes N; without
 * the mark, so later occurrences do say r:. */
class SfnNull implements Serializable {
    public function serialize() { return null; }
    public function unserialize($data) {}
}
class SfnSleep {
    public $a = 1;
    public function __sleep() { return 5; }
}
$sfnN = new SfnNull;
$sfnO = new stdClass;
echo serialize([$sfnN, $sfnN, $sfnO, $sfnO]), "\n";
$sfnRefs = [$sfnN];
$sfnRefs[1] = &$sfnRefs[0];
echo serialize($sfnRefs), "\n";
echo serialize([$sfnN, $sfnO, $sfnN, $sfnO, [$sfnN]]), "\n";
var_dump(unserialize(serialize([$sfnN, $sfnN])));
echo @serialize([new SfnSleep, $sfnO, $sfnO]), "\n";
?>
--EXPECT--
a:4:{i:0;N;i:1;N;i:2;O:8:"stdClass":0:{}i:3;r:4;}
a:2:{i:0;N;i:1;N;}
a:5:{i:0;N;i:1;O:8:"stdClass":0:{}i:2;N;i:3;r:3;i:4;a:1:{i:0;N;}}
array(2) {
  [0]=>
  NULL
  [1]=>
  NULL
}
a:3:{i:0;N;i:1;O:8:"stdClass":0:{}i:2;r:3;}
