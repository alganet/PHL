--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unset() of a variable-variable converts its name the user-visible way
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class BrokenName {
    public function __toString(): string { throw new Exception("no name"); }
}
${""} = 'kept';
try {
    unset(${new BrokenName});
} catch (Exception $e) {
    echo $e->getMessage(), "\n";
}
var_dump(${""});
$Array = 'also kept';
$names = ['x'];
unset(${$names});
var_dump(isset($Array));
--EXPECTF--
no name
string(4) "kept"

Warning: Array to string conversion in %s on line 14
bool(false)
