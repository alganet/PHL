--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A fiber dropped while suspended builds its traces from its current resumer
--FILE--
<?php

$fiber = new Fiber(function (): void {
    try {
        try {
            try {
                echo "fiber\n";
                echo Fiber::suspend();
                echo "after await\n";
            } catch (Throwable $exception) {
                echo "inner exit exception caught!\n";
            }
        } catch (Throwable $exception) {
            echo "exit exception caught!\n";
        } finally {
            echo "inner finally\n";
            throw new \Exception("finally exception");
        }
    } catch (Exception $exception) {
        echo $exception->getMessage(), "\n";
    } finally {
        echo "outer finally\n";
    }

    try {
        echo Fiber::suspend();
    } catch (FiberError $exception) {
        echo $exception->getMessage(), "\n";
    }
});

$fiber->start();

unset($fiber); // Destroy fiber object, executing finally block.

echo "done\n";

?>
--EXPECT--
fiber
inner finally
finally exception
outer finally
Cannot suspend in a force-closed fiber
done
