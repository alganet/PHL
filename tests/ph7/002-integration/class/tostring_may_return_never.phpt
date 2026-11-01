--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
__toString() may declare never as its return type
--FILE--
<?php
class N { public function __toString(): never { throw new RuntimeException("no text"); } }
try { echo new N; } catch (RuntimeException $e) { echo $e->getMessage(), "\n"; }
try { $s = (string) new N; } catch (RuntimeException $e) { echo $e->getMessage(), "\n"; }
var_dump(new N instanceof Stringable);
var_dump((string)(new ReflectionMethod('N', '__toString'))->getReturnType());
--EXPECT--
no text
no text
bool(true)
string(5) "never"
