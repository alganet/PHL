--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference argument through a property of an undefined variable does not define it
--FILE--
<?php
function fill(&$slot) { $slot = 'filled'; }
function scope(): void {
    try {
        fill($missing->name);
    } catch (Error $e) {
        echo $e->getMessage(), "\n";
    }
    var_dump(array_key_exists('missing', get_defined_vars()));
    try {
        fill($absent->inner->name);
    } catch (Error $e) {
        echo $e->getMessage(), "\n";
    }
    var_dump(array_key_exists('absent', get_defined_vars()));
    fill($list['key']);
    var_dump($list);
}
scope();
--EXPECT--
Attempt to modify property "name" on null
bool(false)
Attempt to modify property "inner" on null
bool(false)
array(1) {
  ["key"]=>
  string(6) "filled"
}
