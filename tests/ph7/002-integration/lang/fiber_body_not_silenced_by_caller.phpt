--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An @ around a fiber's start or resume does not silence the fiber's body
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$fiber = new Fiber(function () {
    echo @$quiet, "body: own @ still silences\n";
    trigger_error('started under @', E_USER_WARNING);
    Fiber::suspend();
    trigger_error('resumed under @', E_USER_WARNING);
    echo @$quiet, "body: done\n";
});
@$fiber->start();
trigger_error('main between', E_USER_WARNING);
@$fiber->resume();

$silent = new Fiber(function () {
    echo @$quiet, "inner @ around a suspend\n";
    @Fiber::suspend();
    trigger_error('after the inner @ suspend', E_USER_WARNING);
});
$silent->start();
trigger_error('main after a suspend inside @', E_USER_WARNING);
$silent->resume();
?>
--EXPECTF--
body: own @ still silences

Warning: started under @ in %s on line 4

Warning: main between in %s on line 10

Warning: resumed under @ in %s on line 6
body: done
inner @ around a suspend

Warning: main after a suspend inside @ in %s on line 19

Warning: after the inner @ suspend in %s on line 16
