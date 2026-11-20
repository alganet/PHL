--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A form in a table mode past fostered content, and a </table> a template cell or caption has no table for
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
foreach (["<tr><head><table><p><form></select><template>", "x<table><select><frame><form><col><image>", "<table><div><form></table>", "<table><tr><td><form></table>", "<template><caption></table>", "<template><th></table>", "<template><td></table>", "<template><caption><frame></table>", "<table><caption></table>"] as $html) {
  echo "== $html\n";
  $d = Dom\HTMLDocument::createFromString("<!DOCTYPE html>" . $html);
  echo $d->saveHtml($d->body), "\n";
}
--EXPECTF--
== <tr><head><table><p><form></select><template>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 17-18 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 21-24 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 37-40 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 44-49 in %s on line 4
<body><p><form></form><template></template></p><table></table></body>
== x<table><select><frame><form><col><image>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 33-37 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 40-43 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 51-55 in %s on line 4
<body>x<select><form></form></select><table><colgroup><col></colgroup></table></body>
== <table><div><form></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 29-32 in %s on line 4
<body><div><form></form></div><table></table></body>
== <table><tr><td><form></table>

Warning: Dom\HTMLDocument::createFromString(): tree error missing-element-in-open-elements-stack in Entity, line: 1, column: 39-43 in %s on line 4
<body><table><tbody><tr><td><form></form></td></tr></tbody></table></body>
== <template><caption></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 37-41 in %s on line 4
<body></body>
== <template><th></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 32-36 in %s on line 4
<body></body>
== <template><td></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 32-36 in %s on line 4
<body></body>
== <template><caption><frame></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 36-40 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 44-48 in %s on line 4
<body></body>
== <table><caption></table>
<body><table><caption></caption></table></body>
