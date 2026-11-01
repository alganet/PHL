--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure in a static property default takes object handle #1, not #0
--FILE--
<?php
class Hooks {
    public static Closure $onLoad = static function (): string {
        return "loaded";
    };
}
var_dump(Hooks::$onLoad);
echo (Hooks::$onLoad)(), "\n";
var_dump(new stdClass);
--EXPECTF--
object(Closure)#1 (3) {
  ["name"]=>
  string(%d) "{closure:%s:3}"
  ["file"]=>
  string(%d) "%s"
  ["line"]=>
  int(3)
}
loaded
object(stdClass)#2 (0) {
}
