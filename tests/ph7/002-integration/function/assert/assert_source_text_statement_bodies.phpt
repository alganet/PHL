--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A failing assert() lays a closure's or a class's body out one statement per line
--INI--
zend.assertions=1
--FILE--
<?php
$b = 1;
$cases = [
    fn() => assert(false && function ($a, $c) use ($b) { if ($a) { return 1; } elseif ($c) { echo 2; } else { foreach ([1] as $k => $v) { (void) f(); } } while (0) {} for ($i = 0; $i < 1; $i++) {} }),
    fn() => assert(false && static function (?int $x): ?int { return $x; }),
    fn() => assert(false && function () {}),
    fn() => assert(false && function () { try { x(); } catch (E $e) { y(); } finally { z(); } do { w(); } while (0); }),
    fn() => assert(false && function () { switch (1) { case 1: break; default: x(); } }),
    fn() => assert(false && function () { $a = match (1) { 1 => 2, default => 3 }; }),
    fn() => assert(false && new class { const X = 1; function m() {} static final protected function s() {} var $v; final const Y = 2; static public $w; }),
    fn() => assert(false && function () { abstract class Q { abstract function x(); } }),
    fn() => assert(false && new class { public function __construct(public private(set) bool $b = false { final set => $this->b = true; }) {} }),
    fn() => assert(false && fn($x) => $x + 1),
];
foreach ($cases as $case) {
    try {
        $case();
    } catch (AssertionError $e) {
        echo $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
assert(false && function ($a, $c) use($b) {
    if ($a) {
        return 1;
    } elseif ($c) {
        echo 2;
    } else {
        foreach ([1] as $k => $v) {
            (void)f();
        }
    }
    while (0) {
    }
    for ($i = 0; $i < 1; $i++) {
    }
})
assert(false && static function (?int $x): ?int {
    return $x;
})
assert(false && function () {
})
assert(false && function () {
    try {
        x();
    } catch (E $e) {
        y();
    } finally {
        z();
    }
    do {
        w();
    } while (0);
})
assert(false && function () {
    switch (1) {
        case 1:
            break;
        default:
            x();
    }
})
assert(false && function () {
    $a = match (1) {
        1 => 2,
        default => 3,
    };
})
assert(false && new class {
    public const X = 1;
    public function m() {
    }

    protected static final function s() {
    }

    public $v;
    public final const Y = 2;
    public static $w;
})
assert(false && function () {
    abstract class Q {
        public abstract function x();

    }

})
assert(false && new class {
    public function __construct(public private(set) bool $b = false {
        final set => $this->b = true;
    }) {
    }

})
assert(false && fn($x) => $x + 1)
