--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An op after a multi-line operand stands on the line of the operand's last node
--FILE--
<?php
function f($a) { return $a; }
function line(Throwable $e) { echo get_class($e), " ", $e->getLine(), "\n"; }
set_error_handler(function ($no, $msg, $file, $line) { echo "warn $line\n"; return true; });
class It implements IteratorAggregate {
    function getIterator(): Iterator {
        echo "getIterator from ", debug_backtrace()[0]['line'], "\n";
        return new ArrayIterator([1]);
    }
}
foreach (f(
    1
) as $v) {}
foreach (
    f(2)
    as $k => $v) {}
foreach (new It(
    1
) as $v) {}
function g() {
    yield from new It(
        1,
        2
    );
}
foreach (g() as $v) {}
function r(): int { return f(
    "x"
); }
try { r(); } catch (TypeError $e) { line($e); }
try { throw f(
    1
); } catch (Error $e) { line($e); }
try {
    $x = 1 + f(
        []
    );
} catch (Error $e) { line($e); }
echo f(
    []
), "\n";
try { throw f(1, function () {
    return 2;
}); } catch (Error $e) { line($e); }
try { throw f(1, "a
  b"); } catch (Error $e) { line($e); }
try { throw f(1, PHP_EOL
  ); } catch (Error $e) { line($e); }
?>
--EXPECT--
warn 12
warn 15
getIterator from 18
getIterator from 23
TypeError 28
Error 32
TypeError 36
warn 40
Array
Error 44
Error 45
Error 47
