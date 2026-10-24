--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_resources() lists every live resource keyed by id in id order -- the standard handles and the default context included -- filters by type ("Unknown" for the closed ones a value still holds), drops what has been freed, and refuses a name that is no resource type
--FILE--
<?php
function show($a) { $o = []; foreach ($a as $k => $r) { $o[] = $k . ':' . get_resource_type($r); } return implode(' ', $o); }
echo show(get_resources()), "\n";
$f = fopen(__FILE__, 'r');
$d = opendir(__DIR__);
$c = stream_context_create();
echo show(get_resources()), "\n";
echo show(get_resources('stream-context')), "\n";
fclose($f);
echo show(get_resources('Unknown')), "\n";
$f = null;
echo show(get_resources('Unknown')), "|\n";
echo count(get_resources()), "\n";
closedir($d);
unset($d, $c);
echo show(get_resources()), "\n";
try { get_resources('curl'); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
var_dump(get_resources(null) == get_resources());
--EXPECT--
1:stream 2:stream 3:stream
1:stream 2:stream 3:stream 4:stream-context 5:stream 6:stream 7:stream-context
4:stream-context 7:stream-context
5:Unknown
|
6
1:stream 2:stream 3:stream 4:stream-context
get_resources(): Argument #1 ($type) must be a valid resource type
bool(true)
