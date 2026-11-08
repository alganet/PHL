--TEST--
spl_autoload_register() resolves self and parent against the registering class, so two classes' ['self', 'load'] stay apart
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=-1
--FILE--
<?php
class First { static function init() { spl_autoload_register(['self', 'load']); spl_autoload_register('self::load'); }
              static function load($c) { echo "First::load($c)\n"; } }
class Second extends First { static function init2() { spl_autoload_register(['parent', 'load']); spl_autoload_register(['self', 'load']); }
              static function load($c) { echo "Second::load($c)\n"; } }
First::init();
Second::init2();
foreach (spl_autoload_functions() as $f) echo json_encode($f), "\n";
class_exists('Nope');
--EXPECTF--

Deprecated: Use of "self" in callables is deprecated in %s on line 2

Deprecated: Use of "self" in callables is deprecated in %s on line 2

Deprecated: Use of "parent" in callables is deprecated in %s on line 4

Deprecated: Use of "self" in callables is deprecated in %s on line 4
["First","load"]
["Second","load"]
First::load(Nope)
Second::load(Nope)
