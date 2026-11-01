--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A local's destructor run as its function returns is called from the call's line
--FILE--
<?php
class Tracer {
    public $payload;
    public function __destruct() {
        $frame = (new Exception)->getTrace()[0];
        echo $frame['function'], " at line ", $frame['line'], "\n";
    }
}

function scoped($arg) {
    $arg = str_repeat('A', 3);
    $tracer = new Tracer();
    $tracer->payload = $arg;
}

function dynamic($arg) {
    $$arg = 1;
    $tracer = new Tracer();
    $tracer->payload = $arg;
}

scoped('x');
dynamic('y');
echo "done\n";
--EXPECT--
__destruct at line 22
__destruct at line 23
done
