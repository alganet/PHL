--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A compound concatenation converts its left operand first
--FILE--
<?php
set_error_handler(function ($n, $s) { echo "W: $s\n"; return true; });
$a = [1]; try { $a .= new stdClass; } catch (Error $e) { echo $e->getMessage(), "\n"; } var_dump($a);
$o = new stdClass; try { $o .= [1]; } catch (Error $e) { echo $e->getMessage(), "\n"; } var_dump($o instanceof stdClass);
$n = null; $n .= [1]; var_dump($n);
$a = [1]; $a .= [2]; var_dump($a);
$i = 5; try { $i .= new stdClass; } catch (Error $e) { echo $e->getMessage(), "\n"; } var_dump($i);
$p = new stdClass; $p->x = [1]; try { $p->x .= new stdClass; } catch (Error $e) { echo $e->getMessage(), "\n"; } var_dump($p->x);
$arr = [[1]]; try { $arr[0] .= new stdClass; } catch (Error $e) { echo $e->getMessage(), "\n"; } var_dump($arr[0]);
$s = "a"; for ($i = 0; $i < 5; $i++) $s .= $i; echo $s, "\n"; $x = 5; $x .= "b"; var_dump($x); $n = null; $n .= "q"; var_dump($n); class T { function __toString(): string { echo "ts\n"; return "T"; } } $t = new T; $t .= "z"; var_dump($t); $u = "u"; $u .= new T; var_dump($u); $s2 = "s"; $s2 .= $s2; var_dump($s2); $arr = ["a"]; $arr[0] .= "b"; $obj = new stdClass; $obj->p = 1; $obj->p .= "c"; var_dump($arr, $obj->p);
--EXPECT--
W: Array to string conversion
Object of class stdClass could not be converted to string
array(1) {
  [0]=>
  int(1)
}
Object of class stdClass could not be converted to string
bool(true)
W: Array to string conversion
string(5) "Array"
W: Array to string conversion
W: Array to string conversion
string(10) "ArrayArray"
Object of class stdClass could not be converted to string
int(5)
W: Array to string conversion
Object of class stdClass could not be converted to string
array(1) {
  [0]=>
  int(1)
}
W: Array to string conversion
Object of class stdClass could not be converted to string
array(1) {
  [0]=>
  int(1)
}
a01234
string(2) "5b"
string(1) "q"
ts
string(2) "Tz"
ts
string(2) "uT"
string(2) "ss"
array(1) {
  [0]=>
  string(2) "ab"
}
string(2) "1c"
