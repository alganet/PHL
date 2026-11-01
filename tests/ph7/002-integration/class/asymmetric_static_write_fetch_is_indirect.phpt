--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A write fetch of an asymmetric-visibility static is an indirect modification
--FILE--
<?php
class Config {
    public private(set) static int $level = 1;
    public private(set) static array $tags = [];
    public private(set) static stdClass $meta;
    public static function init() { self::$meta = new stdClass; }
    public static function bump() { self::$level++; self::$tags[] = "in"; }
}
Config::init();
$tries = [
    'plain store' => function () { Config::$level = 5; },
    'pre-increment' => function () { ++Config::$level; },
    'post-decrement' => function () { Config::$level--; },
    'compound' => function () { Config::$level .= "x"; },
    'append' => function () { Config::$tags[] = "out"; },
    'reference source' => function () { $r = &Config::$level; },
    'reference target' => function () { $v = 9; Config::$level = &$v; },
    'object member' => function () { Config::$meta->name = "ok"; },
];
foreach ($tries as $what => $try) {
    try {
        $try();
        echo "$what: allowed\n";
    } catch (Error $e) {
        echo "$what: ", $e->getMessage(), "\n";
    }
}
Config::bump();
var_dump(Config::$level, Config::$tags, Config::$meta);
--EXPECT--
plain store: Cannot modify private(set) property Config::$level from global scope
pre-increment: Cannot indirectly modify private(set) property Config::$level from global scope
post-decrement: Cannot indirectly modify private(set) property Config::$level from global scope
compound: Cannot indirectly modify private(set) property Config::$level from global scope
append: Cannot indirectly modify private(set) property Config::$tags from global scope
reference source: Cannot indirectly modify private(set) property Config::$level from global scope
reference target: Cannot indirectly modify private(set) property Config::$level from global scope
object member: allowed
int(2)
array(1) {
  [0]=>
  string(2) "in"
}
object(stdClass)#1 (1) {
  ["name"]=>
  string(2) "ok"
}
