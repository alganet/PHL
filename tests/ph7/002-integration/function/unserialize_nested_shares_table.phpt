--TEST--
An unserialize() inside a Serializable's unserialize() continues the outer call's back-reference numbering
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
error_reporting=E_ALL & ~E_DEPRECATED
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Holder implements Serializable {
    public $data;
    function serialize() { return serialize($this->data); }
    function unserialize($data) { $this->data = unserialize($data); }
}
class Woken {
    public $n = 0;
    function __wakeup() { echo "wakeup\n"; $this->n++; }
}
// A nested unserialize() inside Serializable::unserialize() continues the
// outer call's numbering: R:2 and r:2 name the outer payload's values.
$inner = 'R:2;';
var_dump(@unserialize('a:2:{i:0;i:7;i:1;C:6:"Holder":' . strlen($inner) . ':{' . $inner . '}}'));
$inner = 'r:2;';
$out = @unserialize('a:2:{i:0;O:5:"Woken":0:{}i:1;C:6:"Holder":' . strlen($inner) . ':{' . $inner . '}}');
var_dump($out[0] === $out[1]->data, $out[0]->n);
// ...and its own values take the next numbers, so the outer payload can name them.
$inner = 'O:5:"Woken":0:{}';
$out = @unserialize('a:2:{i:0;C:6:"Holder":' . strlen($inner) . ':{' . $inner . '}i:1;r:3;}');
var_dump($out[0]->data === $out[1]);
// The depth count goes on too: 2 levels outside plus 4 inside pass a max_depth of 5.
class Deep implements Serializable {
    function serialize() { return ''; }
    function unserialize($s) {
        var_dump(@unserialize('a:1:{i:0;a:1:{i:0;a:1:{i:0;a:1:{i:0;i:1;}}}}') !== false);
        var_dump(unserialize('a:1:{i:0;a:1:{i:0;a:1:{i:0;i:1;}}}') !== false);
        // ...unless this call names a max_depth of its own
        var_dump(unserialize('a:1:{i:0;a:1:{i:0;a:1:{i:0;a:1:{i:0;i:1;}}}}', ['max_depth' => 4]) !== false);
    }
}
var_dump(is_array(unserialize('a:1:{i:0;a:1:{i:0;C:4:"Deep":0:{}}}', ['max_depth' => 5])));
// A fresh call on its own still refuses an outermost R:.
var_dump(@unserialize('R:1;'));
?>
--EXPECTF--
array(2) {
  [0]=>
  int(7)
  [1]=>
  object(Holder)#1 (1) {
    ["data"]=>
    int(7)
  }
}
wakeup
bool(true)
int(1)
wakeup
bool(true)
bool(false)
bool(true)
bool(true)
bool(true)
bool(false)
