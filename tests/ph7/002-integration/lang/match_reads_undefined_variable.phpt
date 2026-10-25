--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A match warns of an undefined variable it reads and creates none
--FILE--
<?php
set_error_handler(function ($no, $msg, $f, $line) { echo "  warning: $msg @$line\n"; return true; });
echo match (1) { $u1 => "a", 1 => "b" }, "\n";
echo match (1) { 1 => $u2, default => "d" }, "|\n";
echo match ($u3) { null => "null" }, "\n";
echo match ($u4) { default => "lone default" }, "\n";
echo match ($u5) { 2 => 3, default => "default last" }, "\n";
function g() { yield match (1) { $u6 => 1, 1 => $u7 }; }
foreach (g() as $q) { var_dump($q); }
var_dump(array_keys(array_intersect_key(get_defined_vars(),
    array_flip(["u1", "u2", "u3", "u4", "u5"]))));
echo match (1) { 1 => $made = 7 }, $made, "\n";
--EXPECT--
  warning: Undefined variable $u1 @3
b
  warning: Undefined variable $u2 @4
|
  warning: Undefined variable $u3 @5
null
lone default
  warning: Undefined variable $u5 @7
default last
  warning: Undefined variable $u6 @8
  warning: Undefined variable $u7 @8
NULL
array(0) {
}
77
