--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A non-public attribute constructor is refused in new's words
--FILE--
<?php
class P { private function __construct() {} }
try { new P; } catch (Error $e) { echo $e->getMessage(), "\n"; }
try { (new ReflectionClass("P"))->newInstance(); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
#[Attribute] class Q { private function __construct() {} }
#[Q] function f() {}
try { (new ReflectionFunction("f"))->getAttributes()[0]->newInstance(); } catch (Error $e) { echo $e->getMessage(), "\n"; }
--EXPECT--
Call to private P::__construct() from global scope
ReflectionException: Access to non-public constructor of class P
Call to private Q::__construct() from global scope
