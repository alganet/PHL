--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference offsetGet hands nested writes the variable it returned
--FILE--
<?php
class Box implements ArrayAccess {
    public $d = [];
    public function &offsetGet($k): mixed { if (!isset($this->d[$k])) $this->d[$k] = null; return $this->d[$k]; }
    public function offsetSet($k, $v): void { echo "set\n"; $this->d[$k] = $v; }
    public function offsetExists($k): bool { return isset($this->d[$k]); }
    public function offsetUnset($k): void { unset($this->d[$k]); }
}
$b = new Box;
$b['a']['x'] = 1;
$b['a']['y'][] = 2;
$r = &$b['n'];
$r = 5;
$b['s'] = 'plain';
echo json_encode($b->d), "\n";
--EXPECT--
set
{"a":{"x":1,"y":[2]},"n":5,"s":"plain"}
