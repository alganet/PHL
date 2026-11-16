--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
CHAR_MAX is defined: the mark localeconv() puts in a field the locale leaves unset
--DESCRIPTION--
php registers the C library's CHAR_MAX in ext/standard, between PATHINFO_ALL
and LC_CTYPE: the value localeconv() answers for every numeric field the
locale does not set (all of them in the C locale), so a script compares
against it. localeconv() answered it here, but the constant was undefined.
Its value is the platform's (127 where char is signed, 255 where not).
--FILE--
<?php
setlocale(LC_ALL, 'C');
$l = localeconv();
var_dump(defined('CHAR_MAX'), in_array(CHAR_MAX, [127, 255], true));
foreach (['int_frac_digits', 'frac_digits', 'p_cs_precedes', 'p_sep_by_space', 'n_cs_precedes',
    'n_sep_by_space', 'p_sign_posn', 'n_sign_posn'] as $k) {
    echo $k, ': ', var_export($l[$k] === CHAR_MAX, true), "\n";
}
$std = array_keys(get_defined_constants(true)['standard']);
$i = array_search('CHAR_MAX', $std);
echo $std[$i - 1], ' ', $std[$i], ' ', $std[$i + 1], "\n";
echo (new ReflectionConstant('CHAR_MAX'))->getExtensionName(), "\n";
?>
--EXPECT--
bool(true)
bool(true)
int_frac_digits: true
frac_digits: true
p_cs_precedes: true
p_sep_by_space: true
n_cs_precedes: true
n_sep_by_space: true
p_sign_posn: true
n_sign_posn: true
PATHINFO_ALL CHAR_MAX LC_CTYPE
standard