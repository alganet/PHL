--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
dl() refuses as php does on the way to loading: a name with a directory in it, and a library the dynamic loader cannot open under extension_dir as NAME or as NAME.so -- the loader's own error quoted for each; extension_dir is a system setting and refuses the empty value
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die('skip module names and paths are Windows ones there'); ?>
--INI--
enable_dl=1
extension_dir=/nonexistent-phl-dl-dir
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "warning: $msg\n"; return true; });
foreach (['nope', 'nope.so', '/tmp/x.so', 'a/b'] as $n) {
    echo json_encode($n), ' => ';
    var_dump(dl($n));
}
var_dump(ini_get('extension_dir'), ini_set('extension_dir', '/elsewhere'), PHP_SHLIB_SUFFIX);
var_dump(is_string(PHP_EXTENSION_DIR) && PHP_EXTENSION_DIR !== '');
--EXPECTF--
"nope" => warning: dl(): Unable to load dynamic library 'nope' (tried: /nonexistent-phl-dl-dir/nope (%A), /nonexistent-phl-dl-dir/nope.so (%A))
bool(false)
"nope.so" => warning: dl(): Unable to load dynamic library 'nope.so' (tried: /nonexistent-phl-dl-dir/nope.so (%A), /nonexistent-phl-dl-dir/nope.so.so (%A))
bool(false)
"\/tmp\/x.so" => warning: dl(): Temporary module name should contain only filename
bool(false)
"a\/b" => warning: dl(): Temporary module name should contain only filename
bool(false)
string(23) "/nonexistent-phl-dl-dir"
bool(false)
string(2) "so"
bool(true)
