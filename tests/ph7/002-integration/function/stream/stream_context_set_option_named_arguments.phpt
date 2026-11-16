--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
stream_context_set_option() takes its second argument by php's name, wrapper_or_options
--FILE--
<?php
// The four-argument stream_context_set_option() names its second parameter
// $wrapper_or_options, so a named-argument call spells it that way.
$c = stream_context_create();
var_dump(stream_context_set_option($c, wrapper_or_options: 'http', option_name: 'method', value: 'POST'));
var_dump(stream_context_get_options($c));
var_dump(stream_context_set_option(context: $c, value: 3, option_name: 'timeout', wrapper_or_options: 'http'));
var_dump(stream_context_get_options($c)['http']['timeout']);
$p = (new ReflectionFunction('stream_context_set_option'))->getParameters()[1];
var_dump($p->getName(), $p->getPosition());
--EXPECT--
bool(true)
array(1) {
  ["http"]=>
  array(1) {
    ["method"]=>
    string(4) "POST"
  }
}
bool(true)
int(3)
string(18) "wrapper_or_options"
int(1)
