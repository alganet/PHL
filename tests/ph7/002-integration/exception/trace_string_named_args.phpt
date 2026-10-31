--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trace string writes an argument with a string key as name: value
--INI--
zend.exception_ignore_args=0
zend.exception_string_param_max_len=15
--FILE--
<?php
function collect(...$r) { throw new Exception('in body'); }
try { collect(1, k: 2, l: [3]); } catch (Exception $e) { echo explode("\n", $e->getTraceAsString())[0] === '#0 ' . __FILE__ . '(3): collect(1, k: 2, l: Array)' ? "body: ok\n" : $e->getTraceAsString() . "\n"; }
$e = new Exception;
$r = new ReflectionProperty(Exception::class, 'trace');
$r->setValue($e, [['function' => 'f', 'args' => ['k' => 1, 2, 'name' => 'v']]]);
echo $e->getTraceAsString(), "\n";
--EXPECT--
body: ok
#0 [internal function]: f(k: 1, 2, name: 'v')
#1 {main}
