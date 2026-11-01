--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Extending a class whose variance checks wait settles them in that loader
--INI--
display_errors=1
log_errors=0
html_errors=0
zend.exception_ignore_args=1
--FILE--
<?php
spl_autoload_register(function ($class) {
    echo "load $class\n";
    if ($class === 'Shape') {
        class Shape {
            public function grow(): Shape { return $this; }
        }
    } elseif ($class === 'Circle') {
        class Circle extends Shape {
            public function grow(): Blob { return new Blob; }
        }
    } else {
        class Blob {}
        class Ring extends Circle {}
        echo "not reached\n";
    }
});
new Circle;
--EXPECTF--
load Circle
load Shape
load Blob

Fatal error: Declaration of Circle::grow(): Blob must be compatible with Shape::grow(): Shape in %s on line 10
Stack trace:
#0 %s(9): {closure:%s:2}()
#1 %s(18): {closure:%s:2}()
#2 {main}
