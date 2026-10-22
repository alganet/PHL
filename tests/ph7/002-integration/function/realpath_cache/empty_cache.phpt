--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
realpath_cache_size() and realpath_cache_get() answer an empty cache, as php does with realpath_cache_size=0 -- this engine resolves every path afresh and keeps no cache at all
--INI--
realpath_cache_size=0
--FILE--
<?php
// With the cache turned off php keeps nothing, which is this engine's state
// always: no bytes used and no entries, however many paths were resolved.
realpath(__DIR__);
realpath(sys_get_temp_dir());
var_dump(realpath_cache_size(), realpath_cache_get());
foreach (['realpath_cache_size', 'realpath_cache_get'] as $f) {
    try { $f(1); } catch (ArgumentCountError $e) { echo $e->getMessage(), "\n"; }
}
--EXPECT--
int(0)
array(0) {
}
realpath_cache_size() expects exactly 0 arguments, 1 given
realpath_cache_get() expects exactly 0 arguments, 1 given
