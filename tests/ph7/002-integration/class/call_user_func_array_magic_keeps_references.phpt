--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
call_user_func_array() hands __call the references its array holds
--FILE--
<?php
function bump(&$value) { $value++; }
class Forwarder {
    public function __call($name, $args) {
        $key = array_key_first($args);
        bump($args[$key]);
        $args[$key] += 10;
    }
    public static function __callStatic($name, $args) {
        $args[0] = "replaced";
    }
}
$forwarder = new Forwarder();

$counter = 1;
call_user_func_array([$forwarder, 'anything'], [&$counter]);
var_dump($counter);

$label = "original";
call_user_func_array('Forwarder::other', [&$label]);
var_dump($label);

$copy = 1;
call_user_func_array([$forwarder, 'anything'], [$copy]);
var_dump($copy);

$named = 1;
call_user_func_array([$forwarder, 'anything'], ['first' => &$named]);
var_dump($named);
--EXPECT--
int(12)
string(8) "replaced"
int(1)
int(12)
