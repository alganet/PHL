--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
set_time_limit() writes max_execution_time and answers whether the write took
--INI--
max_execution_time=0
--FILE--
<?php
// set_time_limit() is one write to max_execution_time, which ini_get() reads back.
var_dump(ini_get('max_execution_time'));
var_dump(set_time_limit(30), ini_get('max_execution_time'));
var_dump(set_time_limit(0), ini_get('max_execution_time'));
var_dump(set_time_limit(-5), ini_get('max_execution_time'));
var_dump(set_time_limit("12"), ini_get('max_execution_time'));
try { set_time_limit("abc"); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
try { set_time_limit(); } catch (ArgumentCountError $e) { echo $e->getMessage(), "\n"; }
$f = new ReflectionFunction('set_time_limit');
echo $f->getExtensionName(), ' ', $f->getNumberOfParameters(), ' ', $f->getReturnType(), ' ', $f->getParameters()[0]->getType(), "\n";
set_time_limit(0);
--EXPECT--
string(1) "0"
bool(true)
string(2) "30"
bool(true)
string(1) "0"
bool(true)
string(2) "-5"
bool(true)
string(2) "12"
set_time_limit(): Argument #1 ($seconds) must be of type int, string given
set_time_limit() expects exactly 1 argument, 0 given
standard 1 bool int
