--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
zend.enable_gc and gc_enable()/gc_disable() are one switch
--FILE--
<?php
// gc_enable()/gc_disable() write zend.enable_gc, and a write of the directive
// turns the collector on or off by php's boolean reading of the value.
var_dump(ini_get('zend.enable_gc'), gc_enabled());
gc_disable(); var_dump(ini_get('zend.enable_gc'), gc_enabled());
gc_enable(); var_dump(ini_get('zend.enable_gc'), gc_enabled());
var_dump(ini_set('zend.enable_gc', '0'), gc_enabled(), ini_get('zend.enable_gc'));
var_dump(ini_set('zend.enable_gc', 'yes'), gc_enabled(), ini_get('zend.enable_gc'));
var_dump(ini_set('zend.enable_gc', 'off'), gc_enabled(), gc_status()['running'] ?? null);
ini_restore('zend.enable_gc'); var_dump(gc_enabled(), ini_get('zend.enable_gc'));
var_dump(ini_get_all('core', true)['zend.enable_gc']);
gc_disable(); var_dump(ini_get_all('core', true)['zend.enable_gc']);
--EXPECT--
string(1) "1"
bool(true)
string(1) "0"
bool(false)
string(1) "1"
bool(true)
string(1) "1"
bool(false)
string(1) "0"
string(1) "0"
bool(true)
string(3) "yes"
string(3) "yes"
bool(false)
bool(false)
bool(true)
string(1) "1"
array(3) {
  ["global_value"]=>
  string(1) "1"
  ["local_value"]=>
  string(1) "1"
  ["access"]=>
  int(7)
}
array(3) {
  ["global_value"]=>
  string(1) "1"
  ["local_value"]=>
  string(1) "0"
  ["access"]=>
  int(7)
}
