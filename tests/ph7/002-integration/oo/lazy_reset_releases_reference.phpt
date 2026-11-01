--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Resetting an object as lazy lets go of a reference to its property
--FILE--
<?php
class C {
    public int $a;
    public $u = 'default';
    public function __construct() { $this->a = 1; $this->u = 'built'; }
}
$rc = new ReflectionClass(C::class);
foreach (['ghost', 'proxy'] as $kind) {
    echo "# $kind\n";
    $obj = new C();
    $ref = &$obj->a;
    $u = &$obj->u;
    if ($kind === 'ghost') {
        $rc->resetAsLazyGhost($obj, function ($o) { echo "init\n"; $o->__construct(); });
    } else {
        $rc->resetAsLazyProxy($obj, function () { echo "init\n"; return new C(); });
    }
    var_dump($ref, $u);
    $ref = 'no longer typed';
    $u = 'not the property';
    var_dump($obj->a, $obj->u);
    unset($ref, $u);
}
--EXPECT--
# ghost
int(1)
string(5) "built"
init
int(1)
string(5) "built"
# proxy
int(1)
string(5) "built"
init
int(1)
string(5) "built"
