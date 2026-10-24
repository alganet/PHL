--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
max_memory_limit (php 8.5) caps memory_limit: a value above it is clamped with php's warning, -1 is clamped in silence, and the maximum itself can only be set at startup
--INI--
max_memory_limit=256M
memory_limit=128M
--FILE--
<?php
set_error_handler(function ($n, $s) { echo "  W: $s\n"; return true; });
var_dump(ini_get('max_memory_limit'));
echo "below the maximum is taken as written:\n";
var_dump(ini_set('memory_limit', '64M'), ini_get('memory_limit'));
echo "above it is clamped, with php's warning:\n";
var_dump(ini_set('memory_limit', '512M'), ini_get('memory_limit'));
echo "-1 asks for none, and is clamped in silence:\n";
var_dump(ini_set('memory_limit', '-1'), ini_get('memory_limit'));
echo "the maximum itself is php.ini-only:\n";
var_dump(ini_set('max_memory_limit', '1G'), ini_get('max_memory_limit'));
$all = ini_get_all();
var_dump($all['max_memory_limit']['access']);
--EXPECT--
string(4) "256M"
below the maximum is taken as written:
string(4) "128M"
string(3) "64M"
above it is clamped, with php's warning:
  W: Failed to set memory_limit to 536870912 bytes. Setting to max_memory_limit instead (currently: 268435456 bytes)
string(3) "64M"
string(4) "256M"
-1 asks for none, and is clamped in silence:
string(4) "256M"
string(4) "256M"
the maximum itself is php.ini-only:
bool(false)
string(4) "256M"
int(4)
