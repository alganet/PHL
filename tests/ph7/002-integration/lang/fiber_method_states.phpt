--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Fiber methods on a fiber never started, finished, or ended by a throw
--FILE--
<?php
$calls = [
    'resume' => fn($f) => $f->resume(),
    'throw' => fn($f) => $f->throw(new Exception("x")),
    'getReturn' => fn($f) => $f->getReturn(),
    'isStarted' => fn($f) => $f->isStarted(),
    'isSuspended' => fn($f) => $f->isSuspended(),
    'isRunning' => fn($f) => $f->isRunning(),
    'isTerminated' => fn($f) => $f->isTerminated(),
];
foreach (['fresh', 'done', 'threw'] as $state) {
    foreach ($calls as $name => $call) {
        $f = new Fiber(function () use ($state) { if ($state === 'threw') throw new LogicException("t"); return 5; });
        if ($state !== 'fresh') { try { $f->start(); } catch (LogicException $e) {} }
        try { $r = $call($f); echo "$state $name: ", var_export($r, true), "\n"; }
        catch (Throwable $e) { echo "$state $name: ", get_class($e), ": ", $e->getMessage(), "\n"; }
    }
}
--EXPECT--
fresh resume: FiberError: Cannot resume a fiber that is not suspended
fresh throw: FiberError: Cannot resume a fiber that is not suspended
fresh getReturn: FiberError: Cannot get fiber return value: The fiber has not been started
fresh isStarted: false
fresh isSuspended: false
fresh isRunning: false
fresh isTerminated: false
done resume: FiberError: Cannot resume a fiber that is not suspended
done throw: FiberError: Cannot resume a fiber that is not suspended
done getReturn: 5
done isStarted: true
done isSuspended: false
done isRunning: false
done isTerminated: true
threw resume: FiberError: Cannot resume a fiber that is not suspended
threw throw: FiberError: Cannot resume a fiber that is not suspended
threw getReturn: FiberError: Cannot get fiber return value: The fiber threw an exception
threw isStarted: true
threw isSuspended: false
threw isRunning: false
threw isTerminated: true
