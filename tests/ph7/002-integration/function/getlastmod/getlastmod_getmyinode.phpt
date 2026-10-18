--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
getlastmod() and getmyinode() describe the main script
--FILE--
<?php
// getlastmod() and getmyinode() describe the MAIN script: its mtime and inode, as
// stat() reports them, wherever the call is made from.
var_dump(getlastmod() === filemtime(__FILE__), getmyinode() === fileinode(__FILE__));
var_dump(is_int(getlastmod()), is_int(getmyinode()));
foreach (['getlastmod', 'getmyinode'] as $fn) { $r = new ReflectionFunction($fn); echo $fn, ' ', $r->getExtensionName(), ' ', $r->getNumberOfParameters(), ' ', $r->getReturnType(), "\n"; }
// from an included file, still the main script's
$inc = sys_get_temp_dir() . '/phl_lm_' . getmypid() . '.php';
file_put_contents($inc, '<?php return [getlastmod(), getmyinode()];');
touch($inc, filemtime(__FILE__) - 100);
var_dump((include $inc) === [filemtime(__FILE__), fileinode(__FILE__)]);
unlink($inc);
--EXPECT--
bool(true)
bool(true)
bool(true)
bool(true)
getlastmod standard 0 int|false
getmyinode standard 0 int|false
bool(true)
