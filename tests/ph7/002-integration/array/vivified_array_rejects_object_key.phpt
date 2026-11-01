--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An object or array key on a variable that becomes an array is a TypeError
--FILE--
<?php
try { $u[function(){}] = 1; } catch (Error $e) { echo $e->getMessage(), "\n"; }
var_dump(isset($u), $u ?? "unset");
try { $w[new stdClass] = 1; } catch (Error $e) { echo $e->getMessage(), "\n"; }
var_dump($w ?? "unset");
$n = null; try { $n[[1]] = 1; } catch (Error $e) { echo $e->getMessage(), "\n"; } var_dump($n);
--EXPECT--
Cannot access offset of type Closure on array
bool(true)
array(0) {
}
Cannot access offset of type stdClass on array
array(0) {
}
Cannot access offset of type array on array
array(0) {
}
