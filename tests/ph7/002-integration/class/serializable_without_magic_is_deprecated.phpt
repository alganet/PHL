--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A concrete class implementing Serializable without __serialize() and __unserialize() is deprecated
--INI--
error_reporting=-1
display_errors=1
log_errors=0
--FILE--
<?php
class A implements Serializable { function serialize() {} function unserialize($d) {} }
class B implements Serializable { function serialize() {} function unserialize($d) {} function __serialize(): array { return []; } function __unserialize(array $a): void {} }
class B2 implements Serializable { function serialize() {} function unserialize($d) {} function __serialize(): array { return []; } }
function f() { return new class implements Serializable { function serialize() {} function unserialize($d) {} }; }
f(); f();
interface I extends Serializable {}
abstract class C implements I {}
class E extends C { function serialize() {} function unserialize($d) {} }
class D extends A {}
class G extends B {}
class H extends ArrayObject {}
echo "done\n";
--EXPECTF--

Deprecated: A implements the Serializable interface, which is deprecated. Implement __serialize() and __unserialize() instead (or in addition, if support for old PHP versions is necessary) in %s on line 2

Deprecated: B2 implements the Serializable interface, which is deprecated. Implement __serialize() and __unserialize() instead (or in addition, if support for old PHP versions is necessary) in %s on line 4

Deprecated: Serializable@anonymous implements the Serializable interface, which is deprecated. Implement __serialize() and __unserialize() instead (or in addition, if support for old PHP versions is necessary) in %s on line 5

Deprecated: E implements the Serializable interface, which is deprecated. Implement __serialize() and __unserialize() instead (or in addition, if support for old PHP versions is necessary) in %s on line 9

Deprecated: D implements the Serializable interface, which is deprecated. Implement __serialize() and __unserialize() instead (or in addition, if support for old PHP versions is necessary) in %s on line 10
done
