--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An offsetExists() that drops the container's last other reference
--FILE--
<?php
class Drops implements ArrayAccess {
    public function offsetExists($x): bool { $GLOBALS['d'] = 24; return true; }
    public function offsetGet($x): mixed { echo get_class($this), "\n"; return 42; }
    public function offsetSet($x, $y): void { echo "set\n"; }
    public function offsetUnset($x): void {}
}
$d = new Drops;
var_dump($d['k'] ?? 12);
var_dump($d);
$d = new Drops;
var_dump(empty($d['k']));
$d = new Drops;
$d['k'] ??= 5;
var_dump($d);
?>
--EXPECT--
Drops
int(42)
int(24)
Drops
bool(false)
Drops
int(24)
