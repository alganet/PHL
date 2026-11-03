--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
file_put_contents() refuses a resource that is not an open stream
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$f = sys_get_temp_dir() . '/phl_fpc_res_' . getmypid();
$ctx = stream_context_create();
try { var_dump(file_put_contents($f, $ctx)); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
var_dump(file_exists($f));
$fp = fopen('php://memory', 'w+'); fwrite($fp, 'abc'); rewind($fp);
var_dump(file_put_contents($f, $fp), file_get_contents($f));
fclose($fp);
try { var_dump(file_put_contents($f, $fp)); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
var_dump(file_get_contents($f));
unlink($f);
--EXPECTF--
file_put_contents(): supplied resource is not a valid stream resource
bool(false)
int(3)
string(3) "abc"
file_put_contents(): supplied resource is not a valid stream resource
string(3) "abc"
