--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php's directives with nothing to act on in a CLI engine exist, with php's defaults and access levels
--DESCRIPTION--
CGI's doc_root, user_dir and .user.ini, a debug build's report_zend_debug and
report_memleaks,
the realpath cache, dl()'s enable_dl, zend.multibyte's detect_unicode and the
CLI's forced implicit_flush. php reports each one through ini_get(),
ini_get_all() and ReflectionExtension. A SYSTEM directive refuses ini_set().
ini_get() answered false for all of them here.
--FILE--
<?php
$names = ['doc_root', 'enable_dl', 'implicit_flush', 'realpath_cache_size', 'realpath_cache_ttl',
          'report_memleaks', 'report_zend_debug', 'user_dir', 'user_ini.cache_ttl', 'user_ini.filename',
          'zend.detect_unicode', 'zend.signal_check'];
// Asked before ini_get_all(), which sorts php's directive table in place.
$core = array_keys((new ReflectionExtension('Core'))->getINIEntries());
echo implode(' ', array_values(array_intersect($core, $names))), "\n";
$all = ini_get_all(null, true);
foreach ($names as $d) {
    // enable_dl is the one a distribution's php.ini commonly switches off.
    $show = fn() => $d === 'enable_dl' ? '-' : var_export(ini_get($d), true);
    echo $d, ": ", $show(), " access=", $all[$d]['access'] ?? 'missing',
        " ini_set=", var_export(ini_set($d, '0'), true), " now=", $show(), "\n";
}
echo implode(' ', array_values(array_intersect(array_keys(ini_get_all()), $names))), "\n";
?>
--EXPECT--
enable_dl implicit_flush report_memleaks report_zend_debug doc_root user_dir realpath_cache_size realpath_cache_ttl user_ini.filename user_ini.cache_ttl zend.detect_unicode zend.signal_check
doc_root: '' access=4 ini_set=false now=''
enable_dl: - access=4 ini_set=false now=-
implicit_flush: '1' access=7 ini_set='1' now='0'
realpath_cache_size: '4096K' access=4 ini_set=false now='4096K'
realpath_cache_ttl: '120' access=4 ini_set=false now='120'
report_memleaks: '1' access=7 ini_set='1' now='0'
report_zend_debug: '0' access=7 ini_set='0' now='0'
user_dir: '' access=4 ini_set=false now=''
user_ini.cache_ttl: '300' access=4 ini_set=false now='300'
user_ini.filename: '.user.ini' access=4 ini_set=false now='.user.ini'
zend.detect_unicode: '1' access=7 ini_set='1' now='0'
zend.signal_check: '0' access=4 ini_set=false now='0'
doc_root enable_dl implicit_flush realpath_cache_size realpath_cache_ttl report_memleaks report_zend_debug user_dir user_ini.cache_ttl user_ini.filename zend.detect_unicode zend.signal_check
