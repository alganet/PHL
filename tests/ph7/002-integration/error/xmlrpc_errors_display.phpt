--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
xmlrpc_errors displays a diagnostic as an XML-RPC fault
--INI--
display_errors=1
log_errors=0
xmlrpc_errors=1
xmlrpc_error_number=42
zend.exception_ignore_args=1
--FILE--
<?php
// php_error_cb: LABEL:MESSAGE in FILE on line N inside a methodResponse fault
// whose faultCode is xmlrpc_error_number; no blank line before, none after.
echo "start\n";
echo hex2bin('abc');
trigger_error('user <b>&', E_USER_NOTICE);
ini_set('xmlrpc_error_number', '7');
var_dump(ini_set('xmlrpc_errors', '0'));
$a = [];
echo $a['k'];
echo "\n";
function f() { throw new LogicException('boom'); }
f();
?>
--EXPECTF--
start
<?xml version="1.0"?><methodResponse><fault><value><struct><member><name>faultCode</name><value><int>42</int></value></member><member><name>faultString</name><value><string>Warning:hex2bin(): Hexadecimal input string must have an even length in %s on line 5</string></value></member></struct></value></fault></methodResponse><?xml version="1.0"?><methodResponse><fault><value><struct><member><name>faultCode</name><value><int>42</int></value></member><member><name>faultString</name><value><string>Notice:user <b>& in %s on line 6</string></value></member></struct></value></fault></methodResponse>bool(false)
<?xml version="1.0"?><methodResponse><fault><value><struct><member><name>faultCode</name><value><int>7</int></value></member><member><name>faultString</name><value><string>Warning:Undefined array key "k" in %s on line 10</string></value></member></struct></value></fault></methodResponse>
<?xml version="1.0"?><methodResponse><fault><value><struct><member><name>faultCode</name><value><int>7</int></value></member><member><name>faultString</name><value><string>Fatal error:Uncaught LogicException: boom in %s:12
Stack trace:
#0 %s(13): f()
#1 {main}
  thrown in %s on line 12</string></value></member></struct></value></fault></methodResponse>