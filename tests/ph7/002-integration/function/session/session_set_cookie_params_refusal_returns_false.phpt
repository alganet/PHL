--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
session_set_cookie_params() writes in php's order and answers false at the first value refused
--INI--
session.gc_probability=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
function show() { $p = session_get_cookie_params(); echo json_encode([$p['lifetime'], $p['path'], $p['domain'], $p['secure'], $p['httponly'], $p['samesite']]), "\n"; }
var_dump(session_set_cookie_params(["lifetime" => -10])); show();
var_dump(session_set_cookie_params(["path" => "/a", "lifetime" => -1, "domain" => "x.y"])); show();
var_dump(session_set_cookie_params(["samesite" => "Lax", "secure" => true, "lifetime" => 5, "path" => "/p", "path" => "/q"])); show();
var_dump(session_set_cookie_params([0 => 1, "bogus" => 2, "httponly" => 1])); show();
var_dump(session_set_cookie_params(-3, "/z")); show();
var_dump(session_set_cookie_params(7, "/z", "d.e", true, null)); show();
try { session_set_cookie_params([5 => 1]); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
ob_end_flush();
--EXPECTF--

Warning: session_set_cookie_params(): CookieLifetime cannot be negative in %s on line 4
bool(false)
[0,"\/","",false,false,""]

Warning: session_set_cookie_params(): CookieLifetime cannot be negative in %s on line 5
bool(false)
[0,"\/","",false,false,""]
bool(true)
[5,"\/q","",true,false,"Lax"]

Warning: session_set_cookie_params(): Argument #1 ($lifetime_or_options) cannot contain numeric keys in %s on line 7

Warning: session_set_cookie_params(): Argument #1 ($lifetime_or_options) contains an unrecognized key "bogus" in %s on line 7
bool(true)
[5,"\/q","",true,true,"Lax"]

Warning: session_set_cookie_params(): CookieLifetime cannot be negative in %s on line 8
bool(false)
[5,"\/q","",true,true,"Lax"]
bool(true)
[7,"\/z","d.e",true,true,"Lax"]

Warning: session_set_cookie_params(): Argument #1 ($lifetime_or_options) cannot contain numeric keys in %s on line 10
session_set_cookie_params(): Argument #1 ($lifetime_or_options) must contain at least 1 valid key
