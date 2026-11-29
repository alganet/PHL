--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php's build-path constants are defined, in php's order and shape
--DESCRIPTION--
PHP_PREFIX, PHP_BINDIR and the other installation paths, DEFAULT_INCLUDE_PATH,
the two PEAR directories and the two php.ini locations are core constants in
every php build (PHP_MANDIR in all but Windows); here only PHP_EXTENSION_DIR
was. Their VALUES belong to the build (PHL answers upstream's default one,
and an empty php.ini search path: it searches none), so what is pinned is
what holds in any build: each is a string, they are registered in php's
order, PEAR_EXTENSION_DIR is the extension directory, and the program, library
and data directories sit under the prefix.
--FILE--
<?php
$names = ['DEFAULT_INCLUDE_PATH', 'PEAR_INSTALL_DIR', 'PEAR_EXTENSION_DIR', 'PHP_EXTENSION_DIR',
    'PHP_PREFIX', 'PHP_BINDIR', 'PHP_SBINDIR', 'PHP_MANDIR', 'PHP_LIBDIR', 'PHP_DATADIR',
    'PHP_SYSCONFDIR', 'PHP_LOCALSTATEDIR', 'PHP_CONFIG_FILE_PATH', 'PHP_CONFIG_FILE_SCAN_DIR'];
// PHP_MANDIR: every build but Windows
var_dump(defined('PHP_MANDIR') === (PHP_OS_FAMILY !== 'Windows'));
if (PHP_OS_FAMILY === 'Windows') {
    $names = array_values(array_diff($names, ['PHP_MANDIR']));
}
foreach (array_diff($names, ['PHP_MANDIR']) as $n) {   // (its line above says it all)
    echo $n, ': ', defined($n) ? gettype(constant($n)) : 'undefined', "\n";
}
$core = array_keys(get_defined_constants(true)['Core']);
$order = array_values(array_intersect($core, $names));
var_dump($order === $names);
// ...right after PHP_OS_FAMILY, where php registers them
var_dump(array_slice($core, array_search('PHP_OS_FAMILY', $core) + 1, count($names)) === $names);
var_dump(PEAR_EXTENSION_DIR === PHP_EXTENSION_DIR);
foreach (['PHP_BINDIR', 'PHP_SBINDIR', 'PHP_LIBDIR', 'PHP_DATADIR'] as $n) {
    echo $n, ' under the prefix: ', var_export(str_starts_with(constant($n), PHP_PREFIX), true), "\n";
}
?>
--EXPECT--
bool(true)
DEFAULT_INCLUDE_PATH: string
PEAR_INSTALL_DIR: string
PEAR_EXTENSION_DIR: string
PHP_EXTENSION_DIR: string
PHP_PREFIX: string
PHP_BINDIR: string
PHP_SBINDIR: string
PHP_LIBDIR: string
PHP_DATADIR: string
PHP_SYSCONFDIR: string
PHP_LOCALSTATEDIR: string
PHP_CONFIG_FILE_PATH: string
PHP_CONFIG_FILE_SCAN_DIR: string
bool(true)
bool(true)
bool(true)
PHP_BINDIR under the prefix: true
PHP_SBINDIR under the prefix: true
PHP_LIBDIR under the prefix: true
PHP_DATADIR under the prefix: true