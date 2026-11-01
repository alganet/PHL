--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fiber.stack_size is a directive Fiber::start() reads, refusing one under 8192 bytes
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function start(string $label) {
    $fiber = new Fiber(function () use ($label) { echo $label, ": body ran\n"; });
    try {
        $fiber->start();
    } catch (Throwable $e) {
        echo $label, ': ', get_class($e), ': ', $e->getMessage(), "\n";
    }
}

var_dump(ini_get('fiber.stack_size'));
start('untouched');
foreach (['', '0', '4096', '64K', '-1', 'abc'] as $value) {
    echo "set '$value': ";
    var_dump(ini_set('fiber.stack_size', $value));
    start("'" . ini_get('fiber.stack_size') . "'");
}
ini_restore('fiber.stack_size');
start('restored');
?>
--EXPECTF--
string(0) ""
untouched: body ran
set '': string(0) ""
'': Exception: Fiber stack size is too small, it needs to be at least 8192 bytes
set '0': string(0) ""
'0': Exception: Fiber stack size is too small, it needs to be at least 8192 bytes
set '4096': string(1) "0"
'4096': Exception: Fiber stack size is too small, it needs to be at least 8192 bytes
set '64K': string(4) "4096"
'64K': body ran
set '-1': 
Warning: fiber.stack_size must be a positive number in %s on line 15
bool(false)
'64K': body ran
set 'abc': 
Warning: Invalid "fiber.stack_size" setting. Invalid quantity "abc": no valid leading digits, interpreting as "0" for backwards compatibility in %s on line 15
string(3) "64K"
'abc': Exception: Fiber stack size is too small, it needs to be at least 8192 bytes
restored: body ran
