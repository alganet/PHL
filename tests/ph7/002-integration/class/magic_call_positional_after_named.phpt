--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A positional argument after a named one is refused on the way to __call
--FILE--
<?php
class Trampoline {
    public function __call($name, $args) { echo "$name ", json_encode($args), "\n"; }
    public static function __callStatic($name, $args) { echo "static $name ", json_encode($args), "\n"; }
}
$o = new Trampoline;
$cases = [
    fn() => call_user_func_array([$o, 'one'], ['a' => 'b', 1]),
    fn() => forward_static_call_array([$o, 'two'], ['a' => 'b', 1]),
    fn() => call_user_func_array(['Trampoline', 'three'], ['k' => 1, 2]),
    fn() => $o->four(...['a' => 1, 2]),
    fn() => call_user_func_array([$o, 'six'], [1, 'a' => 2]),
];
foreach ($cases as $case) {
    try {
        $case();
    } catch (Error $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
Error: Cannot use positional argument after named argument
Error: Cannot use positional argument after named argument
Error: Cannot use positional argument after named argument
Error: Cannot use positional argument after named argument during unpacking
six {"0":1,"a":2}
