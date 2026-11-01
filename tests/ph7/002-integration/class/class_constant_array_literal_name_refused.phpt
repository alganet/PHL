--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array literal as a dynamic class constant name is refused, not converted
--FILE--
<?php
class Settings { const MODE = 'fast'; }
$names = [
    'array' => fn() => Settings::{[]},
    'list' => fn() => Settings::{['MODE']},
    'string' => fn() => Settings::{'MO' . 'DE'},
];
foreach ($names as $label => $fetch) {
    try {
        var_dump($fetch());
    } catch (Error $e) {
        echo "$label: ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
array: TypeError: Cannot use value of type array as class constant name
list: TypeError: Cannot use value of type array as class constant name
string(4) "fast"
