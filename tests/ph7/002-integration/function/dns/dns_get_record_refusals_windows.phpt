--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
dns_get_record() refuses what php's Windows build refuses, with its constants
--DESCRIPTION--
php's Windows build (DnsQuery) has no CAA record type: no DNS_CAA constant, and DNS_ALL without its bit. Expectation taken from php.exe on Windows.
--SKIPIF--
<?php if (PHP_OS_FAMILY !== 'Windows') echo "skip php's Windows DNS build; see the twin"; ?>
--FILE--
<?php
// nothing here reaches a resolver: the constants, and every refusal php
// makes before it asks one
var_dump(DNS_A, DNS_NS, DNS_CNAME, DNS_SOA, DNS_PTR, DNS_HINFO, DNS_MX,
    DNS_TXT, DNS_A6, DNS_SRV, DNS_NAPTR, DNS_AAAA, DNS_ANY, DNS_ALL);
var_dump(DNS_ALL === (DNS_A | DNS_NS | DNS_CNAME | DNS_SOA | DNS_PTR | DNS_HINFO
    | DNS_MX | DNS_TXT | DNS_A6 | DNS_SRV | DNS_NAPTR | DNS_AAAA));
foreach ([12345678, DNS_ALL | DNS_ANY, -1, 0x20000000] as $type) {
    try { dns_get_record("nothing.invalid", $type); echo "$type: asked\n"; }
    catch (ValueError $e) { echo "$type: ", $e->getMessage(), "\n"; }
}
foreach ([0, 70000, -5] as $type) {
    try { dns_get_record("nothing.invalid", $type, $a, $b, true); }
    catch (ValueError $e) { echo "raw $type: ", $e->getMessage(), "\n"; }
}
$auth = ['old']; $extra = ['old'];
try { dns_get_record("nothing.invalid", 12345678, $auth, $extra); } catch (ValueError $e) {}
var_dump($auth, $extra);
try { dns_get_record("nothing\0.invalid"); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
var_dump(function_exists('dns_get_record'), defined('DNS_CAA'));
--EXPECT--
int(1)
int(2)
int(16)
int(32)
int(2048)
int(4096)
int(16384)
int(32768)
int(16777216)
int(33554432)
int(67108864)
int(134217728)
int(268435456)
int(251713587)
bool(true)
12345678: dns_get_record(): Argument #2 ($type) must be a DNS_* constant
520149043: dns_get_record(): Argument #2 ($type) must be a DNS_* constant
-1: dns_get_record(): Argument #2 ($type) must be a DNS_* constant
536870912: dns_get_record(): Argument #2 ($type) must be a DNS_* constant
raw 0: dns_get_record(): Argument #2 ($type) must be between 1 and 65535 when argument #5 ($raw) is true
raw 70000: dns_get_record(): Argument #2 ($type) must be between 1 and 65535 when argument #5 ($raw) is true
raw -5: dns_get_record(): Argument #2 ($type) must be between 1 and 65535 when argument #5 ($raw) is true
array(0) {
}
array(0) {
}
dns_get_record(): Argument #1 ($hostname) must not contain any null bytes
bool(true)
bool(false)
