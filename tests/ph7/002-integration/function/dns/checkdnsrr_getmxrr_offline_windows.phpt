--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
checkdnsrr() and getmxrr() answer a name with no records as php's Windows build does
--DESCRIPTION--
php's Windows build refuses a CAA type in checkdnsrr(), and getmxrr() empties its two arrays only once the query has an answer: a name with none, or an empty one, leaves them as they were. Expectation taken from php.exe on Windows.
--SKIPIF--
<?php if (PHP_OS_FAMILY !== 'Windows') echo "skip php's Windows DNS build; see the twin"; ?>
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
CAA: checkdnsrr(): Argument #2 ($type) must be a valid DNS record type
mx: ok
HINFO: checkdnsrr(): Argument #2 ($type) must be a valid DNS record type
 MX: checkdnsrr(): Argument #2 ($type) must be a valid DNS record type
AXFR: checkdnsrr(): Argument #2 ($type) must be a valid DNS record type
: checkdnsrr(): Argument #2 ($type) must be a valid DNS record type
checkdnsrr(): Argument #1 ($hostname) must not be empty
dns_check_record(): Argument #1 ($hostname) must not be empty
bool(false)
array(1) {
  [0]=>
  string(3) "old"
}
array(1) {
  [0]=>
  string(3) "old"
}
bool(false)
array(1) {
  [0]=>
  string(3) "old"
}
array(1) {
  [0]=>
  string(3) "old"
}
bool(false)
array(1) {
  [0]=>
  string(3) "old"
}
array(1) {
  [0]=>
  string(9) "untouched"
}
bool(false)
NULL
