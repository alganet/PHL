--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The SUNFUNCS_RET_* constants are deprecated
--FILE--
<?php
// php 8.4 deprecated the three SUNFUNCS_RET_* constants with date_sunrise()/date_sunset().
set_error_handler(function ($no, $msg) { echo "E$no: $msg\n"; return true; });
var_dump(SUNFUNCS_RET_TIMESTAMP, SUNFUNCS_RET_STRING, SUNFUNCS_RET_DOUBLE);
var_dump(constant('SUNFUNCS_RET_STRING'));
var_dump(defined('SUNFUNCS_RET_DOUBLE'));
$r = new ReflectionConstant('SUNFUNCS_RET_DOUBLE');
var_dump($r->isDeprecated(), $r->getValue());
echo $r;
var_dump(get_defined_constants(true)['date']['SUNFUNCS_RET_STRING']);
--EXPECT--
E8192: Constant SUNFUNCS_RET_TIMESTAMP is deprecated since 8.4, as date_sunrise() and date_sunset() were deprecated in 8.1
E8192: Constant SUNFUNCS_RET_STRING is deprecated since 8.4, as date_sunrise() and date_sunset() were deprecated in 8.1
E8192: Constant SUNFUNCS_RET_DOUBLE is deprecated since 8.4, as date_sunrise() and date_sunset() were deprecated in 8.1
int(0)
int(1)
int(2)
E8192: Constant SUNFUNCS_RET_STRING is deprecated since 8.4, as date_sunrise() and date_sunset() were deprecated in 8.1
int(1)
bool(true)
bool(true)
int(2)
Constant [ <persistent, deprecated> int SUNFUNCS_RET_DOUBLE ] { 2 }
int(1)
