--TEST--
A nested unserialize()'s values stay nameable after its answer is taken apart, and a failed one keeps its numbers
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=24575
--FILE--
<?php
// A nested unserialize() continues the outer call's numbering. What it read
// stays nameable after the caller takes its answer apart, and a nested call
// that FAILED keeps the numbers it took -- naming one of those is refused.
class Box implements Serializable {
    public $v;
    public function serialize() { return serialize($this->v); }
    public function unserialize($data) { list($this->v) = [@unserialize($data)]; }
}
class Wrap implements Serializable {
    public $inner;
    public function __construct($i = null) { $this->inner = $i; }
    public function serialize() { return serialize([$this->inner]); }
    public function unserialize($data) { list($this->inner) = unserialize($data); }
}
foreach (['i:7;', 'a:1:{i:0;i:8;}', 'rya'] as $inner) {
    foreach ([3, 4, 5, 6] as $r) {
        $p = 'a:4:{i:0;i:1;i:1;C:3:"Box":' . strlen($inner) . ':{' . $inner . '}i:2;s:1:"z";i:3;R:' . $r . ';}';
        $v = @unserialize($p);
        echo json_encode($inner), " R:$r => ", $v === false ? 'false' : json_encode($v[3]), "\n";
    }
}
$shared = new stdClass;
$shared->tag = 'one';
$s = serialize([new Wrap($shared), new Wrap($shared)]);
echo $s, "\n";
$back = unserialize($s);
var_dump($back[0]->inner === $back[1]->inner, $back[1]->inner->tag);
--EXPECTF--
"i:7;" R:3 => {"v":7}
"i:7;" R:4 => 7
"i:7;" R:5 => "z"
"i:7;" R:6 => false
"a:1:{i:0;i:8;}" R:3 => {"v":[8]}
"a:1:{i:0;i:8;}" R:4 => [8]
"a:1:{i:0;i:8;}" R:5 => 8
"a:1:{i:0;i:8;}" R:6 => "z"
"rya" R:3 => {"v":false}
"rya" R:4 => false
"rya" R:5 => "z"
"rya" R:6 => false
a:2:{i:0;C:4:"Wrap":49:{a:1:{i:0;O:8:"stdClass":1:{s:3:"tag";s:3:"one";}}}i:1;C:4:"Wrap":14:{a:1:{i:0;r:4;}}}
bool(true)
string(3) "one"
