--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An exception handler runs once the throw has unwound every frame: no function, builtin, eval or include under it
--FILE--
<?php
$names = fn() => array_map(fn($f) => str_starts_with($f['function'], '{closure') ? 'closure' : $f['function'], debug_backtrace());
set_exception_handler(function ($e) use ($names) {
    echo json_encode(array_slice($names(), 1)), "\n";
    echo count((new Exception)->getTrace()), "\n";
    echo $e->getMessage(), "\n";
});
$inc = tempnam(sys_get_temp_dir(), 'phl');
file_put_contents($inc, '<?php function thrower() { throw new Exception("deep"); } thrower();');
register_shutdown_function(function () use ($inc) { unlink($inc); echo "removed\n"; });
function outer($inc) {
    array_map(function () use ($inc) { eval('include $inc;'); }, [1]);
}
outer($inc);
--EXPECT--
["closure"]
1
deep
removed
