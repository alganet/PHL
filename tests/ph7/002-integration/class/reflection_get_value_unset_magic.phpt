--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionProperty::getValue() of an unset property asks __get, as a plain read does
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Foo {
    private $bar; public int $typed; protected $p;
    public function __construct() { unset($this->bar, $this->typed, $this->p); }
    public function __get($name) { echo "__get($name)\n"; return "got $name"; }
}
$o = new Foo;
foreach (['bar', 'typed', 'p'] as $n) {
  try { var_dump((new ReflectionProperty(Foo::class, $n))->getValue($o)); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
}
class NoMagic { public $x; function __construct() { unset($this->x); } }
try { var_dump((new ReflectionProperty(NoMagic::class, 'x'))->getValue(new NoMagic)); } catch (Error $e) { echo $e->getMessage(), "\n"; }
// getRawValue() reads a property with no hooks the same way
class Raw { private $q; function __construct() { unset($this->q); } function __get($n) { return "magic $n"; } }
var_dump((new ReflectionProperty(Raw::class, 'q'))->getRawValue(new Raw));
// __get reading the same property through Reflection meets its own guard
class Rec { private $p; function __construct() { unset($this->p); } function __get($n) { return (new ReflectionProperty(self::class, 'p'))->getValue($this); } }
var_dump((new Rec)->p);
?>
--EXPECTF--
__get(bar)
string(7) "got bar"
__get(typed)
TypeError: Value of type string returned from Foo::__get() must be compatible with unset property Foo::$typed of type int
__get(p)
string(5) "got p"

Warning: Undefined property: NoMagic::$x in %s on line 12
NULL
string(7) "magic q"

Warning: Undefined property: Rec::$p in %s on line 17
NULL
