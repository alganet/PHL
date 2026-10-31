--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
No fiber switches while a tick function runs
--FILE--
<?php
declare(ticks=1);
$f = new Fiber(function () { Fiber::suspend(); echo "f resumed\n"; });
$g = new Fiber(function () { echo "g ran\n"; });
$once = false;
register_tick_function(function () use ($f, $g, &$once) {
    if ($once) {
        return;
    }
    $once = true;
    $tries = [
        'start' => fn() => $g->start(),
        'resume' => fn() => $f->resume(),
        'throw' => fn() => $f->throw(new Exception('x')),
    ];
    foreach ($tries as $what => $try) {
        try {
            $try();
            echo "$what ran\n";
        } catch (FiberError $e) {
            echo "$what: ", $e->getMessage(), "\n";
        }
    }
});
$f->start();
echo "outside the tick function\n";
$f->resume();
$g->start();

$h = new Fiber(function () {
    $sent = false;
    register_tick_function(function () use (&$sent) {
        if (!$sent) {
            $sent = true;
            try {
                Fiber::suspend();
            } catch (FiberError $e) {
                echo "suspend: ", $e->getMessage(), "\n";
            }
        }
    });
    $z = 1;
    echo "h done\n";
});
$h->start();
?>
--EXPECT--
start: Cannot switch fibers in current execution context
resume: Cannot switch fibers in current execution context
throw: Cannot switch fibers in current execution context
outside the tick function
f resumed
g ran
suspend: Cannot switch fibers in current execution context
h done
