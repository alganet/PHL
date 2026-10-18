--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
zend.enable_gc set off at startup leaves the cycle collector off
--INI--
zend.enable_gc=0
--FILE--
<?php
// -d zend.enable_gc=off starts the collector off; gc_enable() turns it on.
var_dump(gc_enabled(), ini_get("zend.enable_gc"));
gc_enable();
var_dump(gc_enabled(), ini_get("zend.enable_gc"));
--EXPECT--
bool(false)
string(1) "0"
bool(true)
string(1) "1"
