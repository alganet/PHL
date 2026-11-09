--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A directory iterator opens under the default context only once something made it
--FILE--
<?php
class W { public $context;
 function dir_opendir($p, $o) { var_dump(is_resource($this->context) ? get_resource_type($this->context) : $this->context); return true; }
 function dir_readdir() { return false; } function dir_rewinddir() { return true; } function dir_closedir() { return true; }
 function url_stat($p, $f) { return ["mode" => 040755]; } }
stream_wrapper_register("ww", "W");
new DirectoryIterator("ww://x");
$d = new DirectoryIterator(__DIR__);
$h = opendir(__DIR__);
var_dump((int)$h, is_resource(stream_context_get_default()));
new DirectoryIterator("ww://x");
--EXPECT--
NULL
int(8)
bool(true)
string(14) "stream-context"
