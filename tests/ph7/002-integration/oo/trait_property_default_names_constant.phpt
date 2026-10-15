--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait property default naming a constant is compared by the value it resolves to
--DESCRIPTION--
php compares a trait's property or constant default with the composing
class's as the values its LINKING resolves -- constant names and class
constants included -- so `= K` against `= 1` composes when K is 1, and
`= PHP_INT_MAX` against `= 1` is "the definition differs". Neither is
compared as program text.
--FILE--
<?php
const TpdK = 1;
class TpdP { const K = 1; }
trait TpdT1 { public $p = TpdK; }
class TpdC1 { use TpdT1; public $p = 1; }
trait TpdT2 { public $p = TpdP::K; }
class TpdC2 { use TpdT2; public $p = 1; }
trait TpdT3 { public $p = self::K; }
class TpdC3 { const K = 1; use TpdT3; public $p = 1; }
trait TpdT4 { public $p = PHP_INT_MAX; const Q = PHP_INT_SIZE . 'x'; }
class TpdC4 { use TpdT4; public $p = 9223372036854775807; const Q = "8x"; }
echo "composed\n";
$f = sys_get_temp_dir() . '/phlt-tpd-' . getmypid() . '.php';
file_put_contents($f, '<?php trait TpdT5 { public $p = PHP_INT_MAX; } class TpdC5 { use TpdT5; public $p = 1; }');
register_shutdown_function(fn() => @unlink($f));
include $f;
echo "unreached\n";
?>
--EXPECTF--
composed
%ATpdC5 and TpdT5 define the same property ($p) in the composition of TpdC5. However, the definition differs and is considered incompatible. Class was composed in %s on line 1%A
