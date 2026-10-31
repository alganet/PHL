--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A suspended fiber that is destroyed runs its finally blocks, and no catch
--FILE--
<?php
class D { function __construct(public $n) {} function __destruct() { echo "{$this->n} destroyed\n"; } }
$plain = new Fiber(function (): void {
    $d = new D('plain local');
    try {
        Fiber::suspend();
        echo "not reached\n";
    } catch (Throwable $t) {
        echo "catch must not run\n";
    } finally {
        echo "plain finally\n";
    }
});
$plain->start();
unset($plain);
echo "after unset\n";
$deep = new Fiber(function (): void {
    try {
        array_map(function ($x) { try { Fiber::suspend(); } finally { echo "inner finally\n"; } }, [1]);
    } finally {
        echo "outer finally\n";
    }
});
$deep->start();
$deep = null;
$throws = new Fiber(function (): void { try { Fiber::suspend(); } finally { throw new LogicException('from finally'); } });
$throws->start();
try { unset($throws); } catch (LogicException $e) { echo "caught ", $e->getMessage(), " prev=", var_export($e->getPrevious(), true), "\n"; }
$again = new Fiber(function (): void { try { Fiber::suspend(); } finally { Fiber::suspend(); } });
$again->start();
try { unset($again); } catch (FiberError $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
$late = new Fiber(function (): void { try { Fiber::suspend(); } finally { echo "shutdown finally\n"; } });
$late->start();
echo "done\n";
--EXPECT--
plain finally
plain local destroyed
after unset
inner finally
outer finally
caught from finally prev=NULL
FiberError: Cannot suspend in a force-closed fiber
done
shutdown finally
