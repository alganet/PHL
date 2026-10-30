--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A generator advancing itself is refused
--FILE--
<?php
function gen() {
    $gen = yield 1;
    foreach (['next', 'send', 'current', 'key', 'valid', 'rewind', 'getReturn'] as $m) {
        try { $m === 'send' ? $gen->send(1) : $gen->$m(); echo "$m ok\n"; } catch (Throwable $e) { echo "$m: ", get_class($e), ": ", $e->getMessage(), "\n"; }
    }
    try { $gen->throw(new Exception("x")); } catch (Throwable $e) { echo "throw: ", get_class($e), ": ", $e->getMessage(), "\n"; }
    try { foreach ($gen as $v) {} } catch (Throwable $e) { echo "foreach: ", get_class($e), ": ", $e->getMessage(), "\n"; }
    yield 2;
}
$gen = gen();
$gen->current();
$gen->send($gen);
--EXPECT--
next: Error: Cannot resume an already running generator
send: Error: Cannot resume an already running generator
current ok
key ok
valid ok
rewind: Exception: Cannot rewind a generator that was already run
getReturn: Exception: Cannot get return value of a generator that hasn't returned
throw: Error: Cannot resume an already running generator
foreach: Exception: Cannot rewind a generator that was already run
