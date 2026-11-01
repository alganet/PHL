--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
__clone() may unset a readonly property of the copy once
--FILE--
<?php
class F {
    public function __construct(public readonly stdClass $bar, public readonly int $n = 1) {}
    public function __clone() {
        unset($this->bar);
        try { unset($this->bar); echo "second unset ok\n"; } catch (Error $e) { echo $e->getMessage(), "\n"; }
        $this->bar = new stdClass();
        try { $this->bar = new stdClass(); } catch (Error $e) { echo $e->getMessage(), "\n"; }
        $this->n = 2;
        try { unset($this->n); } catch (Error $e) { echo $e->getMessage(), "\n"; }
    }
    function kill() { try { unset($this->bar); } catch (Error $e) { echo $e->getMessage(), "\n"; } }
}
$f = new F(new stdClass); $g = clone $f; var_dump($g->n); $g->kill();
--EXPECT--
second unset ok
Cannot modify readonly property F::$bar
Cannot unset readonly property F::$n
int(2)
Cannot unset readonly property F::$bar
