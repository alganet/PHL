--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An op after a multi-line anonymous class stands on its arguments, not its body
--FILE--
<?php
function f($a) { return $a; }
function gen() {
    yield from new class(new ArrayIterator([1, 2])) extends IteratorIterator {
        public function key(): mixed {
            echo "key() called from line ", debug_backtrace()[0]['line'], "\n";
            $k = parent::key();
            return $k;
        }
    };
}
foreach (gen() as $k => $v) {}
try { throw f(1, new class {
    function m() {
        return 1;
    }
}); } catch (Error $e) { echo $e->getLine(), "\n"; }
try { throw f(1, new class(
    2
) {
    function m() {
        return 1;
    }
}); } catch (Error $e) { echo $e->getLine(), "\n"; }
?>
--EXPECT--
key() called from line 4
key() called from line 4
13
19
