--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property write on an undefined variable does not define the variable
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function defined_after(string $label, callable $write): void {
    try {
        $write();
    } catch (Error $e) {
        echo "$label: ", $e->getMessage(), "\n";
    }
}
defined_after('assign', function () {
    try { $cfg->name = 'x'; } finally { var_dump(array_key_exists('cfg', get_defined_vars())); }
});
defined_after('append', function () {
    try { $cfg->list[] = 1; } finally { var_dump(array_key_exists('cfg', get_defined_vars())); }
});
defined_after('nested', function () {
    try { $cfg->inner->name = 'x'; } finally { var_dump(array_key_exists('cfg', get_defined_vars())); }
});
defined_after('increment', function () {
    try { $cfg->count++; } finally { var_dump(array_key_exists('cfg', get_defined_vars())); }
});
defined_after('unset', function () {
    unset($cfg->name);
    var_dump(array_key_exists('cfg', get_defined_vars()));
});
defined_after('variable-variable', function () {
    $which = 'cfg';
    try { $$which->name = 'x'; } finally { var_dump(array_key_exists('cfg', get_defined_vars())); }
});
try {
    $missing->field = 1;
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
var_dump($missing);
--EXPECTF--
bool(false)
assign: Attempt to assign property "name" on null
bool(false)
append: Attempt to modify property "list" on null
bool(false)
nested: Attempt to modify property "inner" on null

Warning: Undefined variable $cfg in %s on line 19
bool(false)
increment: Attempt to increment/decrement property "count" on null
bool(false)
bool(true)
variable-variable: Attempt to assign property "name" on null
Attempt to assign property "field" on null

Warning: Undefined variable $missing in %s on line 34
NULL
