--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A second Randomizer::__construct() is a write to its readonly engine
--FILE--
<?php
use Random\Randomizer;
use Random\Engine\Mt19937;
use Random\Engine\PcgOneseq128XslRr64;

final class Counter implements Random\Engine {
    private int $n = 0;
    public function generate(): string { return pack('P', ++$this->n); }
}

// The engine is readonly: a second __construct() is a write to it, whatever
// engine it is handed, and the first engine stays.
$r = new Randomizer(new Mt19937(3));
foreach ([new PcgOneseq128XslRr64(3), new Counter, null] as $engine) {
    try {
        $engine === null ? $r->__construct() : $r->__construct($engine);
        echo "constructed again\n";
    } catch (Error $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
echo get_class($r->engine), " ", $r->getInt(1, 1000), "\n";
echo (new Randomizer(new Mt19937(3)))->getInt(1, 1000), "\n";

$d = new Randomizer();
try {
    $d->__construct(new Counter);
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
echo get_class($d->engine), "\n";
--EXPECT--
Error: Cannot modify readonly property Random\Randomizer::$engine
Error: Cannot modify readonly property Random\Randomizer::$engine
Error: Cannot modify readonly property Random\Randomizer::$engine
Random\Engine\Mt19937 987
987
Cannot modify readonly property Random\Randomizer::$engine
Random\Engine\Secure
