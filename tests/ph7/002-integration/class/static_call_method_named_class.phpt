--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static call to a method named class is no ::class name
--FILE--
<?php
namespace N;
class Obj {
  static function class(){ echo __METHOD__, PHP_EOL; return 7; }
  static function t(){ self::class(); static::class(); echo self::class, static::class, "\n"; }
}
class Kid extends Obj { static function u(){ parent::class(); echo parent::class, "\n"; } }
Obj::class();
\N\Obj::class();
echo Obj::class() + 1, "\n";
("N\\Obj")::class();
echo ("N\\Obj")::class, "|", Obj::class, "\n";
Obj::t(); Kid::u();
$f = Obj::class(...); $f();
--EXPECT--
N\Obj::class
N\Obj::class
N\Obj::class
8
N\Obj::class
N\Obj|N\Obj
N\Obj::class
N\Obj::class
N\ObjN\Obj
N\Obj::class
N\Obj
N\Obj::class
