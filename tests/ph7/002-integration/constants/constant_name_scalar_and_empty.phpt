--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
define(), defined() and constant() take a scalar name as a string, the empty one included
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
var_dump(defined(''), define('', 'empty'), defined(''), constant(''));
var_dump(define(7, 'seven'), defined(7), constant(7), constant('7'));
var_dump(define(1.5, 'float'), constant('1.5'));
var_dump(define(true, 'yes'), constant('1'), constant(true));
var_dump(define('', 'again'), constant(''));

--EXPECTF--
bool(false)
bool(true)
bool(true)
string(5) "empty"
bool(true)
bool(true)
string(5) "seven"
string(5) "seven"
bool(true)
string(5) "float"
bool(true)
string(3) "yes"
string(3) "yes"

Warning: Constant  already defined, this will be an error in PHP 9 in %s on line 6
bool(false)
string(5) "empty"
