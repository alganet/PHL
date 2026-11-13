--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`$o->{$k} .= $v` reads a plain-variable value after the property name, as php does
--DESCRIPTION--
php's property compound assignment reads a plain-variable value between the
property NAME and the property itself: `$o->{$k} .= $v` warns for $k, then $v,
then the undefined property, and an error handler that throws on $v leaves
the property unwritten. Here the value was loaded before the target, so its
warning came ahead of the name's.
--FILE--
<?php
set_error_handler(function($n, $m) { echo "[$m]\n"; return true; });
class C { public static $p = 'a'; }
function nm() { echo "name\n"; return 'p'; }
function vl() { echo "value\n"; return 'x'; }

$o = new stdClass;
$o->{$k} .= $v; var_dump($o);
$o->p = 1; $o->p += $w; var_dump($o->p);
$o->q .= $w; var_dump($o->q);
$k = 'r'; $o->r = 'a'; $o->{$k} .= $k; var_dump($o->r);
$o->s = 'a'; $o->s .= $o->s; var_dump($o->s);
$n = null; try { $n->{$k} .= $v; } catch (Error $e) { echo $e->getMessage(), "\n"; }
class M { public $d = []; function __get($n) { echo "get $n\n"; return 'g'; } function __set($n, $v) { echo "set $n=$v\n"; } }
$m = new M; $m->{$k} .= $v; $m->zz .= $undef2;
$m->d[$k] .= $v; var_dump($m->d);
$o->t = 5; $o->t **= $two; var_dump($o->t);
$s = 'str'; try { $s->{$k} .= $v; } catch (Error $e) { echo $e->getMessage(), "\n"; }
set_error_handler(function($n, $m) { throw new Exception($m); });
try { $o->{$k} .= $vv; } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; } var_dump($o->r);
try { $o->{$kk} .= 'z'; } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
echo "done\n";
--EXPECT--
[Undefined variable $k]
[Undefined variable $v]
[Undefined property: stdClass::$]
object(stdClass)#2 (1) {
  [""]=>
  string(0) ""
}
[Undefined variable $w]
int(1)
[Undefined variable $w]
[Undefined property: stdClass::$q]
string(0) ""
string(2) "ar"
string(2) "aa"
[Undefined variable $v]
Attempt to assign property "r" on null
[Undefined variable $v]
get r
set r=g
[Undefined variable $undef2]
get zz
set zz=g
[Undefined array key "r"]
[Undefined variable $v]
array(1) {
  ["r"]=>
  string(0) ""
}
[Undefined variable $two]
int(1)
[Undefined variable $v]
Attempt to assign property "r" on string
caught Undefined variable $vv
string(2) "ar"
caught Undefined variable $kk
done
