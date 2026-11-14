--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_browser() answers out of the configured browscap file
--DESCRIPTION--
The agent is looked up as a section name, then matched against every pattern
(* and ? over a lowercased agent); an equal pattern ends the search, otherwise
the match with the most literal characters wins, the earlier on a tie, and the
"Default Browser Capability Settings" section answers when nothing matches.
The answer is the pattern as a regex and as written, the section's keys
lowercased, then each Parent's keys it lacks, with on/yes/true read as "1" and
no/off/none/false as "". With no agent given it is the request's
HTTP_USER_AGENT -- on the CLI the environment's, not the script's $_SERVER.
--INI--
browscap=tests/ph7/002-integration/function/get_browser_fixture.ini
display_errors=1
log_errors=0
html_errors=0
--ENV--
HTTP_USER_AGENT=Opera7
--FILE--
<?php
foreach (['Mozilla/5.0 (X11; Linux x86_64) Gecko/20100101 Firefox/115.0', 'Mozilla/5.0 (Windows) Gecko/2010 Firefox/12.5',
    'xx Firefox yy', 'ExactAgent', 'exactagent', 'EXACTLOWER', 'Opera9', 'Operaz', 'Opera', 'something else', ''] as $ua) {
    echo "== $ua\n";
    var_dump(get_browser($ua, true));
}
var_dump(get_browser('ExactAgent'));
var_dump(get_browser()->browser);
$_SERVER['HTTP_USER_AGENT'] = 'xx Firefox';
unset($_SERVER['HTTP_USER_AGENT']);
var_dump(get_browser(null, true)['browser_name_pattern']);
?>
--EXPECT--
== Mozilla/5.0 (X11; Linux x86_64) Gecko/20100101 Firefox/115.0
array(11) {
  ["browser_name_regex"]=>
  string(50) "~^mozilla/5\.0 \(.*linux.*\) gecko/.* firefox/.*$~"
  ["browser_name_pattern"]=>
  string(39) "Mozilla/5.0 (*Linux*) Gecko/* Firefox/*"
  ["parent"]=>
  string(15) "Firefox Generic"
  ["browser"]=>
  string(7) "Firefox"
  ["platform"]=>
  string(5) "Linux"
  ["win64"]=>
  string(1) "1"
  ["cookies"]=>
  string(1) "1"
  ["javascript"]=>
  string(1) "1"
  ["version"]=>
  string(3) "0.0"
  ["comment"]=>
  string(15) "Default Browser"
  ["beta"]=>
  string(0) ""
}
== Mozilla/5.0 (Windows) Gecko/2010 Firefox/12.5
array(11) {
  ["browser_name_regex"]=>
  string(47) "~^mozilla/5\.0 \(.*\) gecko/.* firefox/1.\..*$~"
  ["browser_name_pattern"]=>
  string(36) "Mozilla/5.0 (*) Gecko/* Firefox/1?.*"
  ["parent"]=>
  string(15) "Firefox Generic"
  ["version"]=>
  string(2) "10"
  ["majorver"]=>
  string(1) "1"
  ["browser"]=>
  string(7) "Firefox"
  ["cookies"]=>
  string(1) "1"
  ["javascript"]=>
  string(1) "1"
  ["comment"]=>
  string(15) "Default Browser"
  ["platform"]=>
  string(7) "unknown"
  ["beta"]=>
  string(0) ""
}
== xx Firefox yy
array(10) {
  ["browser_name_regex"]=>
  string(15) "~^.*firefox.*$~"
  ["browser_name_pattern"]=>
  string(9) "*Firefox*"
  ["parent"]=>
  string(15) "Firefox Generic"
  ["version"]=>
  string(3) "any"
  ["browser"]=>
  string(7) "Firefox"
  ["cookies"]=>
  string(1) "1"
  ["javascript"]=>
  string(1) "1"
  ["comment"]=>
  string(15) "Default Browser"
  ["platform"]=>
  string(7) "unknown"
  ["beta"]=>
  string(0) ""
}
== ExactAgent
array(10) {
  ["browser_name_regex"]=>
  string(14) "~^exactagent$~"
  ["browser_name_pattern"]=>
  string(10) "ExactAgent"
  ["parent"]=>
  string(17) "DefaultProperties"
  ["browser"]=>
  string(5) "Exact"
  ["mixed_case"]=>
  string(5) "Value"
  ["comment"]=>
  string(15) "Default Browser"
  ["cookies"]=>
  string(0) ""
  ["javascript"]=>
  string(0) ""
  ["platform"]=>
  string(7) "unknown"
  ["beta"]=>
  string(0) ""
}
== exactagent
array(10) {
  ["browser_name_regex"]=>
  string(14) "~^exactagent$~"
  ["browser_name_pattern"]=>
  string(10) "ExactAgent"
  ["parent"]=>
  string(17) "DefaultProperties"
  ["browser"]=>
  string(5) "Exact"
  ["mixed_case"]=>
  string(5) "Value"
  ["comment"]=>
  string(15) "Default Browser"
  ["cookies"]=>
  string(0) ""
  ["javascript"]=>
  string(0) ""
  ["platform"]=>
  string(7) "unknown"
  ["beta"]=>
  string(0) ""
}
== EXACTLOWER
array(3) {
  ["browser_name_regex"]=>
  string(14) "~^exactlower$~"
  ["browser_name_pattern"]=>
  string(10) "exactlower"
  ["browser"]=>
  string(5) "lower"
}
== Opera9
array(6) {
  ["browser_name_regex"]=>
  string(10) "~^opera.$~"
  ["browser_name_pattern"]=>
  string(6) "Opera?"
  ["parent"]=>
  string(14) "Missing Parent"
  ["browser"]=>
  string(5) "Opera"
  ["alpha"]=>
  string(0) ""
  ["gamma"]=>
  string(1) "1"
}
== Operaz
array(6) {
  ["browser_name_regex"]=>
  string(10) "~^opera.$~"
  ["browser_name_pattern"]=>
  string(6) "Opera?"
  ["parent"]=>
  string(14) "Missing Parent"
  ["browser"]=>
  string(5) "Opera"
  ["alpha"]=>
  string(0) ""
  ["gamma"]=>
  string(1) "1"
}
== Opera
array(9) {
  ["browser_name_regex"]=>
  string(6) "~^.*$~"
  ["browser_name_pattern"]=>
  string(1) "*"
  ["parent"]=>
  string(17) "DefaultProperties"
  ["browser"]=>
  string(4) "Star"
  ["comment"]=>
  string(15) "Default Browser"
  ["cookies"]=>
  string(0) ""
  ["javascript"]=>
  string(0) ""
  ["platform"]=>
  string(7) "unknown"
  ["beta"]=>
  string(0) ""
}
== something else
array(9) {
  ["browser_name_regex"]=>
  string(6) "~^.*$~"
  ["browser_name_pattern"]=>
  string(1) "*"
  ["parent"]=>
  string(17) "DefaultProperties"
  ["browser"]=>
  string(4) "Star"
  ["comment"]=>
  string(15) "Default Browser"
  ["cookies"]=>
  string(0) ""
  ["javascript"]=>
  string(0) ""
  ["platform"]=>
  string(7) "unknown"
  ["beta"]=>
  string(0) ""
}
== 
array(9) {
  ["browser_name_regex"]=>
  string(6) "~^.*$~"
  ["browser_name_pattern"]=>
  string(1) "*"
  ["parent"]=>
  string(17) "DefaultProperties"
  ["browser"]=>
  string(4) "Star"
  ["comment"]=>
  string(15) "Default Browser"
  ["cookies"]=>
  string(0) ""
  ["javascript"]=>
  string(0) ""
  ["platform"]=>
  string(7) "unknown"
  ["beta"]=>
  string(0) ""
}
object(stdClass)#1 (10) {
  ["browser_name_regex"]=>
  string(14) "~^exactagent$~"
  ["browser_name_pattern"]=>
  string(10) "ExactAgent"
  ["parent"]=>
  string(17) "DefaultProperties"
  ["browser"]=>
  string(5) "Exact"
  ["mixed_case"]=>
  string(5) "Value"
  ["comment"]=>
  string(15) "Default Browser"
  ["cookies"]=>
  string(0) ""
  ["javascript"]=>
  string(0) ""
  ["platform"]=>
  string(7) "unknown"
  ["beta"]=>
  string(0) ""
}
string(5) "Opera"
string(6) "Opera?"
