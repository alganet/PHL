--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
checkdnsrr() and getmxrr() answer a name that never resolves, and refuse an empty name or an unknown type
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') echo "skip php's Windows build has no CAA record type: see the _windows twin"; ?>
--FILE--
<?php
// .invalid never resolves (RFC 6761): every answer here holds offline too
var_dump(checkdnsrr("nothing.invalid"), checkdnsrr("nothing.invalid", "a"), dns_check_record("nothing.invalid", "TXT"));
foreach (['A', 'MX', 'NS', 'SOA', 'PTR', 'CNAME', 'AAAA', 'A6', 'SRV', 'NAPTR', 'TXT', 'ANY', 'CAA', 'mx', 'HINFO', ' MX', 'AXFR', ''] as $t) {
    try { checkdnsrr("nothing.invalid", $t); echo "$t: ok\n"; }
    catch (ValueError $e) { echo "$t: ", $e->getMessage(), "\n"; }
}
try { checkdnsrr(""); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
try { dns_check_record("", "A"); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
$m = ['old']; $w = ['old'];
var_dump(getmxrr("nothing.invalid", $m, $w), $m, $w);
$m = ['old']; $w = ['old'];
var_dump(getmxrr("", $m, $w), $m, $w);
$m = ['old']; $w = ['untouched'];
var_dump(dns_get_mx("nothing.invalid", $m), $m, $w);
var_dump(getmxrr("nothing.invalid", $fresh), $fresh);
--EXPECT--
bool(false)
bool(false)
bool(false)
A: ok
MX: ok
NS: ok
SOA: ok
PTR: ok
CNAME: ok
AAAA: ok
A6: ok
SRV: ok
NAPTR: ok
TXT: ok
ANY: ok
CAA: ok
mx: ok
HINFO: checkdnsrr(): Argument #2 ($type) must be a valid DNS record type
 MX: checkdnsrr(): Argument #2 ($type) must be a valid DNS record type
AXFR: checkdnsrr(): Argument #2 ($type) must be a valid DNS record type
: checkdnsrr(): Argument #2 ($type) must be a valid DNS record type
checkdnsrr(): Argument #1 ($hostname) must not be empty
dns_check_record(): Argument #1 ($hostname) must not be empty
bool(false)
array(0) {
}
array(0) {
}
bool(false)
array(0) {
}
array(0) {
}
bool(false)
array(0) {
}
array(1) {
  [0]=>
  string(9) "untouched"
}
bool(false)
array(0) {
}
