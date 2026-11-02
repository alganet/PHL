--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A fiber lets go of its callable, and what it captured, as soon as its body ends
--FILE--
<?php
class Captured {
    public function __construct(public string $name) {}
    public function __destruct() { echo "destroyed {$this->name}\n"; }
}

$c = new Captured('returned');
$body = function () use ($c) { Fiber::suspend(1); return 2; };
unset($c);
$ref = WeakReference::create($body);
$fiber = new Fiber($body);
unset($body);
$fiber->start();
var_dump($ref->get() instanceof Closure);
$fiber->resume();
echo "resumed\n";
var_dump($ref->get(), $fiber->getReturn());

$c = new Captured('threw');
$body = function () use ($c) { Fiber::suspend(); throw new Exception('boom'); };
unset($c);
$fiber = new Fiber($body);
unset($body);
$fiber->start();
try {
    $fiber->resume();
} catch (Exception $e) {
    echo "caught ", $e->getMessage(), "\n";
}

// A finished fiber has let go of its callable, but it was still constructed.
try {
    $fiber->__construct(fn() => 1);
} catch (FiberError $e) {
    echo $e->getMessage(), "\n";
}
echo "end\n";
?>
--EXPECT--
bool(true)
destroyed returned
resumed
NULL
int(2)
destroyed threw
caught boom
Cannot call constructor twice
end
