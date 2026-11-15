--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
http:// wrapper: a host that does not resolve is said whole in the failed open
--DESCRIPTION--
php says a resolver failure twice: the resolver's own warning under the
calling function's name, then the failed-open sentence carrying the same
reason. The second copy lost its last character ("Name or service not
know"). The reason itself is the resolver's, so the two copies are compared
with each other rather than with a fixed text.
--FILE--
<?php
$seen = [];
set_error_handler(function ($no, $msg) use (&$seen) { $seen[] = $msg; return true; });
$r = file_get_contents('http://phl-no-such-host.invalid/x');
restore_error_handler();
var_dump($r, count($seen));
$reason = fn(string $m) => substr($m, (int) strpos($m, 'php_network_getaddresses'));
echo substr($seen[0], 0, strpos($seen[0], ':')), "\n";
echo substr($seen[1], 0, strpos($seen[1], ': php_network')), "\n";
var_dump($reason($seen[0]) === $reason($seen[1]));
var_dump(str_starts_with($reason($seen[1]), 'php_network_getaddresses: getaddrinfo for phl-no-such-host.invalid failed: '));
?>
--EXPECT--
bool(false)
int(2)
file_get_contents()
file_get_contents(http://phl-no-such-host.invalid/x): Failed to open stream
bool(true)
bool(true)