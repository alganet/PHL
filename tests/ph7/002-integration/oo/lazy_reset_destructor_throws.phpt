--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A destructor that throws during a lazy reset leaves the object destructed
--FILE--
<?php
class C {
    public int $a = 1;
    public function __destruct() {
        echo "destruct\n";
        throw new Exception('from the destructor');
    }
}
$r = new ReflectionClass(C::class);
foreach (['ghost', 'proxy'] as $kind) {
    echo "# $kind\n";
    $obj = new C();
    try {
        if ($kind === 'ghost') {
            $r->resetAsLazyGhost($obj, function ($o) { echo "init\n"; });
        } else {
            $r->resetAsLazyProxy($obj, function () { echo "init\n"; return new C; });
        }
    } catch (Exception $e) {
        echo $e->getMessage(), "\n";
    }
    var_dump($r->isUninitializedLazyObject($obj));
    $obj = null;
    echo "released\n";
}
--EXPECT--
# ghost
destruct
from the destructor
bool(false)
released
# proxy
destruct
from the destructor
bool(false)
released
