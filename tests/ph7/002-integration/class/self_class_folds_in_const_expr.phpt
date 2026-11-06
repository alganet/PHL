--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
self::class in a class's constant expression is the class name, folded at compile time
--FILE--
<?php
namespace App;

class Model {
    const KIND = self::class;
    const LABEL = self::class . '!';
    public function find($class = self::class, $list = [self::class], $plain = Model::class) {}
}
trait Finder {
    public function find($class = self::class) {}
}
class UsesFinder { use Finder; }

echo preg_replace("/@@ .*/", "@@ FILE", new \ReflectionMethod(Model::class, 'find'));
echo preg_replace("/@@ .*/", "@@ FILE", new \ReflectionMethod(Finder::class, 'find'));
echo preg_replace("/@@ .*/", "@@ FILE", new \ReflectionMethod(UsesFinder::class, 'find'));
var_dump(Model::KIND, Model::LABEL);
var_dump((new \ReflectionMethod(UsesFinder::class, 'find'))->getParameters()[0]->getDefaultValue());
?>
--EXPECT--
Method [ <user> public method find ] {
  @@ FILE

  - Parameters [3] {
    Parameter #0 [ <optional> $class = 'App\\Model' ]
    Parameter #1 [ <optional> $list = ['App\\Model'] ]
    Parameter #2 [ <optional> $plain = 'App\\Model' ]
  }
}
Method [ <user> public method find ] {
  @@ FILE

  - Parameters [1] {
    Parameter #0 [ <optional> $class = self::class ]
  }
}
Method [ <user> public method find ] {
  @@ FILE

  - Parameters [1] {
    Parameter #0 [ <optional> $class = self::class ]
  }
}
string(9) "App\Model"
string(10) "App\Model!"
string(14) "App\UsesFinder"
