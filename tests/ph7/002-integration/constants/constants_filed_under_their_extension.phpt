--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_defined_constants(true) files each constant under php's extension, once
--DESCRIPTION--
80 engine constants had no row in the extension partition and fell into
Core: the STREAM_*, INFO_* and LC_* families of
standard, date's SUNFUNCS_*, pcre's PCRE_VERSION*. Every Dom\ constant was
listed twice, under dom and again under Core, because the leftover pass
asked the partition by the hash key, whose namespace is folded. Core's own
ZEND_* and PHP_ZTS/PHP_DEBUG sat out of php's order.
--FILE--
<?php
$byExt = get_defined_constants(true);
$where = [];
$twice = [];
foreach ($byExt as $ext => $list) {
    foreach ($list as $name => $value) {
        if (isset($where[$name])) {
            $twice[] = $name;
        }
        $where[$name] = $ext;
    }
}
echo 'listed twice: ', count($twice), "\n";
foreach (['STREAM_USE_PATH', 'STREAM_NOTIFY_CONNECT', 'STREAM_CRYPTO_METHOD_ANY_CLIENT', 'INFO_GENERAL',
          'LC_CTYPE', 'SUNFUNCS_RET_STRING', 'PCRE_VERSION', 'PCRE_JIT_SUPPORT', 'Dom\INDEX_SIZE_ERR',
          'Dom\HTML_NO_DEFAULT_NS', 'ZEND_THREAD_SAFE', 'PHP_ZTS', 'PHP_DEBUG'] as $name) {
    echo $name, ' => ', $where[$name] ?? '-', "\n";
}
$core = array_keys((new ReflectionExtension('Core'))->getConstants());
echo implode(' ', array_values(array_intersect($core, ['DEBUG_BACKTRACE_IGNORE_ARGS', 'ZEND_THREAD_SAFE',
    'ZEND_DEBUG_BUILD', 'TRUE', 'PHP_VERSION_ID', 'PHP_BUILD_DATE', 'PHP_ZTS', 'PHP_DEBUG', 'PHP_OS']))), "\n";
--EXPECT--
listed twice: 0
STREAM_USE_PATH => standard
STREAM_NOTIFY_CONNECT => standard
STREAM_CRYPTO_METHOD_ANY_CLIENT => standard
INFO_GENERAL => standard
LC_CTYPE => standard
SUNFUNCS_RET_STRING => date
PCRE_VERSION => pcre
PCRE_JIT_SUPPORT => pcre
Dom\INDEX_SIZE_ERR => dom
Dom\HTML_NO_DEFAULT_NS => dom
ZEND_THREAD_SAFE => Core
PHP_ZTS => Core
PHP_DEBUG => Core
DEBUG_BACKTRACE_IGNORE_ARGS ZEND_THREAD_SAFE ZEND_DEBUG_BUILD TRUE PHP_VERSION_ID PHP_BUILD_DATE PHP_ZTS PHP_DEBUG PHP_OS
