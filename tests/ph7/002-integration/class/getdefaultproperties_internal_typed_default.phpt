--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
getDefaultProperties() lists an internal class's typed defaults
--FILE--
<?php
// An internal class's typed property with a default is listed with it.
foreach (['Exception', 'Error', 'ArgumentCountError', 'RegexIterator', 'php_user_filter'] as $c) {
    echo $c, ":\n";
    var_dump((new ReflectionClass($c))->getDefaultProperties());
}
// a typed one with NO default stays out (ReflectionMethod's name and class)
var_dump((new ReflectionClass('ReflectionMethod'))->getDefaultProperties());
--EXPECT--
Exception:
array(7) {
  ["message"]=>
  string(0) ""
  ["string"]=>
  string(0) ""
  ["code"]=>
  int(0)
  ["file"]=>
  string(0) ""
  ["line"]=>
  int(0)
  ["trace"]=>
  array(0) {
  }
  ["previous"]=>
  NULL
}
Error:
array(6) {
  ["message"]=>
  string(0) ""
  ["string"]=>
  string(0) ""
  ["code"]=>
  int(0)
  ["file"]=>
  string(0) ""
  ["trace"]=>
  array(0) {
  }
  ["previous"]=>
  NULL
}
ArgumentCountError:
array(3) {
  ["message"]=>
  string(0) ""
  ["code"]=>
  int(0)
  ["file"]=>
  string(0) ""
}
RegexIterator:
array(1) {
  ["replacement"]=>
  NULL
}
php_user_filter:
array(3) {
  ["filtername"]=>
  string(0) ""
  ["params"]=>
  string(0) ""
  ["stream"]=>
  NULL
}
array(0) {
}
