--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
register_tick_function() runs its callbacks in order with their saved arguments every Nth tick; a callback is not re-entered by a tick inside it, unregistering one while it runs is an Error, and unregister_tick_function() removes one registration at a time
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "warn: $msg\n"; return true; });
class H {
    public $n = 0;
    function tick($a = null, $b = null) { $this->n++; echo "    H$this->n(", json_encode([$a, $b]), ")\n"; }
    static function st() { echo "    st\n"; }
}
$h = new H;
var_dump(register_tick_function([$h, 'tick'], 'x', [1]));
var_dump(register_tick_function('H::st'));
try { register_tick_function('nope'); } catch (TypeError $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
try { register_tick_function(); } catch (ArgumentCountError $e) { echo $e->getMessage(), "\n"; }
declare(ticks=3) {
    echo "one\n"; echo "two\n"; echo "three\n"; echo "four\n"; echo "five\n"; echo "six\n";
}
unregister_tick_function('H::st');
unregister_tick_function([$h, 'tick']);
// a tick inside the tick function does not call it again
declare(ticks=1);
function self_tick() { echo "    self-in\n"; echo "    self-in2\n"; }
register_tick_function('self_tick');
echo "re-entry\n";
unregister_tick_function('self_tick');
// unregistering while it runs
function unreg() { try { unregister_tick_function('unreg'); } catch (Error $e) { echo "    ", get_class($e), ': ', $e->getMessage(), "\n"; } }
register_tick_function('unreg');
echo "unreg-run\n";
// registering the same twice, removing one at a time
function dup() { echo "    dup\n"; }
register_tick_function('dup'); register_tick_function('dup');
echo "dup2\n";
unregister_tick_function('dup');
echo "dup1\n";
unregister_tick_function('dup');
unregister_tick_function('unreg_never_registered_but_callable_strlen' === 1 ? 'x' : 'strlen');
echo "none\n";
function g() { yield 1; echo "in gen\n"; yield 2; }
register_tick_function(function () { echo "    c\n"; });
foreach (g() as $v) {}
$o = new class { function m() { echo "anon m\n"; } };
$o->m();
echo "end\n";
--EXPECT--
bool(true)
bool(true)
TypeError: register_tick_function(): Argument #1 ($callback) must be a valid callback, function "nope" not found or invalid function name
register_tick_function() expects at least 1 argument, 0 given
one
two
three
    H1(["x",[1]])
    st
four
five
six
    H2(["x",[1]])
    st
    self-in
    self-in2
re-entry
    self-in
    self-in2
    Error: Registered tick function cannot be unregistered while it is being executed
unreg-run
    Error: Registered tick function cannot be unregistered while it is being executed
        dup
Error    dup
:     dup
Registered tick function cannot be unregistered while it is being executed    dup

    dup
    dup
    Error: Registered tick function cannot be unregistered while it is being executed
        dup
    dup
    dup
    dup
Error    dup
    dup
    dup
    dup
:     dup
    dup
    dup
    dup
Registered tick function cannot be unregistered while it is being executed    dup
    dup
    dup
    dup

    dup
    dup
    dup
    dup
    dup
        dup
Error    dup
:     dup
Registered tick function cannot be unregistered while it is being executed    dup

    dup
    dup
    Error: Registered tick function cannot be unregistered while it is being executed
    dup
        dup
Error    dup
:     dup
Registered tick function cannot be unregistered while it is being executed    dup

    dup
    dup
    Error: Registered tick function cannot be unregistered while it is being executed
dup2
        dup
    dup
    dup
    dup
Error    dup
    dup
    dup
    dup
:     dup
    dup
    dup
    dup
Registered tick function cannot be unregistered while it is being executed    dup
    dup
    dup
    dup

    dup
    dup
    dup
    dup
    dup
        dup
Error    dup
:     dup
Registered tick function cannot be unregistered while it is being executed    dup

    dup
    dup
    Error: Registered tick function cannot be unregistered while it is being executed
    dup
        dup
Error    dup
:     dup
Registered tick function cannot be unregistered while it is being executed    dup

    dup
    dup
    Error: Registered tick function cannot be unregistered while it is being executed
        dup
Error    dup
:     dup
Registered tick function cannot be unregistered while it is being executed    dup

    dup
    dup
    Error: Registered tick function cannot be unregistered while it is being executed
dup1
        dup
Error    dup
:     dup
Registered tick function cannot be unregistered while it is being executed    dup

    dup
    dup
    Error: Registered tick function cannot be unregistered while it is being executed
    Error: Registered tick function cannot be unregistered while it is being executed
    Error: Registered tick function cannot be unregistered while it is being executed
none
    Error: Registered tick function cannot be unregistered while it is being executed
        c
Error    c
:     c
Registered tick function cannot be unregistered while it is being executed    c

    c
    c
    Error: Registered tick function cannot be unregistered while it is being executed
        c
Error    c
:     c
Registered tick function cannot be unregistered while it is being executed    c

    c
    c
    Error: Registered tick function cannot be unregistered while it is being executed
in gen
        c
Error    c
:     c
Registered tick function cannot be unregistered while it is being executed    c

    c
    c
    Error: Registered tick function cannot be unregistered while it is being executed
        c
Error    c
:     c
Registered tick function cannot be unregistered while it is being executed    c

    c
    c
    Error: Registered tick function cannot be unregistered while it is being executed
        c
Error    c
:     c
Registered tick function cannot be unregistered while it is being executed    c

    c
    c
    Error: Registered tick function cannot be unregistered while it is being executed
        c
Error    c
:     c
Registered tick function cannot be unregistered while it is being executed    c

    c
    c
    Error: Registered tick function cannot be unregistered while it is being executed
anon m
        c
Error    c
:     c
Registered tick function cannot be unregistered while it is being executed    c

    c
    c
    Error: Registered tick function cannot be unregistered while it is being executed
        c
Error    c
:     c
Registered tick function cannot be unregistered while it is being executed    c

    c
    c
    Error: Registered tick function cannot be unregistered while it is being executed
end
        c
Error    c
:     c
Registered tick function cannot be unregistered while it is being executed    c

    c
    c
    Error: Registered tick function cannot be unregistered while it is being executed
