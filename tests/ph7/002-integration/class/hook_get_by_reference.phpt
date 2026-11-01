--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference get hook hands writes, binds and iteration its variable
--FILE--
<?php
class Box {
    public $items = [] {
        &get { echo "get\n"; return $this->items; }
    }
    public $n = 1 { &get => $this->n; }
    public $virt {
        &get { static $store = []; return $store; }
        set { echo "set ignored\n"; }
    }
}
function bump(&$x) { $x++; }
$b = new Box;
$b->items[] = 1;
$b->items['k'] = 2;
$r = &$b->items;
$r[] = 3;
unset($r);
foreach ($b->items as &$v) {
    $v *= 10;
}
unset($v);
echo json_encode($b->items), "\n";
bump($b->n);
$b->n += 5;
var_dump($b->n);
$b->virt['a'] = 1;
$b->virt = 'x';
echo json_encode($b->virt), "\n";
foreach ($b as $name => &$value) {
    echo "$name\n";
}
--EXPECT--
get
get
get
get
get
{"0":10,"k":20,"1":30}
int(7)
set ignored
{"a":1}
get
items
n
virt
