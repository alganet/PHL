--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
nl_langinfo() answers the C library's locale items
--SKIPIF--
<?php if (PHP_OS_FAMILY !== 'Linux') die('skip glibc item numbers and C-locale answers'); ?>
--FILE--
<?php
// nl_langinfo() asks the C library for an item of the current locale, after
// screening the item against the ones php knows; the item constants are the
// library's own numbers, in ext/standard right after the LC_* family.
setlocale(LC_ALL, 'C');
var_dump(nl_langinfo(CODESET), nl_langinfo(ABDAY_1), nl_langinfo(MON_12), strtr(nl_langinfo(D_T_FMT), ["%" => "pct-"]),
    nl_langinfo(RADIXCHAR), nl_langinfo(THOUSANDS_SEP), nl_langinfo(YESEXPR), nl_langinfo(ERA_YEAR));
var_dump(nl_langinfo(999999));
$c = get_defined_constants(true)['standard'];
$k = array_keys($c);
$i = array_search('LC_MESSAGES', $k);
echo implode(' ', array_slice($k, $i + 1, 76)), "\n", $k[$i + 77], "\n";
var_dump(ABDAY_1, CODESET, DECIMAL_POINT === RADIXCHAR);
$f = new ReflectionFunction('nl_langinfo');
echo $f->getExtensionName(), ' ', $f->getNumberOfParameters(), ' ', $f->getReturnType(), "\n";
--EXPECTF--
string(14) "ANSI_X3.4-1968"
string(3) "Sun"
string(8) "December"
string(41) "pct-a pct-b pct-e pct-H:pct-M:pct-S pct-Y"
string(1) "."
string(0) ""
string(5) "^[yY]"
string(0) ""
PHP Warning:  nl_langinfo(): Item '999999' is not valid in %s on line 8
bool(false)
ABDAY_1 ABDAY_2 ABDAY_3 ABDAY_4 ABDAY_5 ABDAY_6 ABDAY_7 DAY_1 DAY_2 DAY_3 DAY_4 DAY_5 DAY_6 DAY_7 ABMON_1 ABMON_2 ABMON_3 ABMON_4 ABMON_5 ABMON_6 ABMON_7 ABMON_8 ABMON_9 ABMON_10 ABMON_11 ABMON_12 MON_1 MON_2 MON_3 MON_4 MON_5 MON_6 MON_7 MON_8 MON_9 MON_10 MON_11 MON_12 AM_STR PM_STR D_T_FMT D_FMT T_FMT T_FMT_AMPM ERA ERA_YEAR ERA_D_T_FMT ERA_D_FMT ERA_T_FMT ALT_DIGITS INT_CURR_SYMBOL CURRENCY_SYMBOL CRNCYSTR MON_DECIMAL_POINT MON_THOUSANDS_SEP MON_GROUPING POSITIVE_SIGN NEGATIVE_SIGN INT_FRAC_DIGITS FRAC_DIGITS P_CS_PRECEDES P_SEP_BY_SPACE N_CS_PRECEDES N_SEP_BY_SPACE P_SIGN_POSN N_SIGN_POSN DECIMAL_POINT RADIXCHAR THOUSANDS_SEP THOUSEP GROUPING YESEXPR NOEXPR YESSTR NOSTR CODESET
SEEK_SET
int(131072)
int(14)
bool(true)
standard 1 string|false
