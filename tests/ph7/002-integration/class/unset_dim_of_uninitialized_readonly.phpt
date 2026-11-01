--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unset() of an element of an uninitialized readonly property is silent
--FILE--
<?php
class T { public readonly array $a; public readonly array $b; function __construct() { $this->b = [1]; }
  function inner() { try { unset($this->a[0]); echo "in a done\n"; } catch (Error $e) { echo "in a: ", $e->getMessage(), "\n"; }
                     try { unset($this->b[0]); echo "in b done\n"; } catch (Error $e) { echo "in b: ", $e->getMessage(), "\n"; } } }
$t = new T; $t->inner();
try { unset($t->a[0]); echo "out a done\n"; } catch (Error $e) { echo "out a: ", $e->getMessage(), "\n"; }
try { unset($t->b[0]); echo "out b done\n"; } catch (Error $e) { echo "out b: ", $e->getMessage(), "\n"; }
try { unset($t->a[0][1]); echo "out a2 done\n"; } catch (Error $e) { echo "out a2: ", $e->getMessage(), "\n"; }
--EXPECT--
in a done
in b: Cannot indirectly modify readonly property T::$b
out a done
out b: Cannot indirectly modify readonly property T::$b
out a2 done
