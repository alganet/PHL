--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Table-mode errors past fostered content, a nested table, and the tags that close a cell or a caption
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
foreach (["<table><div>x<button></td></table>", "<table><div><frameset></td></table>", "<table><b></tr></table>", "<table><div></caption></table>", "<table><table>", "<table><tr><table>", "<form><table></select><table>", "<table><tr><td><table></table></td></tr></table>", "<table><caption><table></table></caption></table>", "<table><th></button><div><col>", "<table><tr><td><div><tr>", "<table><tr><td><p><td>", "<table><tr><td><span><caption>", "<table><caption><b></td></table>"] as $html) {
  echo "== $html\n";
  $d = Dom\HTMLDocument::createFromString("<!DOCTYPE html>" . $html);
  echo $d->saveHtml($d->body), "\n";
}
foreach (["<table><caption><b></caption></table>", "<table><caption><b><tr></table>", "<table><caption><b><col></table>", "<table><caption><p></caption></table>", "<table><caption><p></table>", "<table><caption></table>", "<table><caption><div><td>"] as $html) {
  echo "== $html\n";
  Dom\HTMLDocument::createFromString("<!DOCTYPE html>" . $html);
}
--EXPECTF--
== <table><div>x<button></td></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 39-40 in %s on line 4
<body><div>x<button></button></div><table></table></body>
== <table><div><frameset></td></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 29-36 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 40-41 in %s on line 4
<body><div></div><table></table></body>
== <table><b></tr></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 28-29 in %s on line 4
<body><b></b><table></table></body>
== <table><div></caption></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 30-36 in %s on line 4
<body><div></div><table></table></body>
== <table><table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 24-28 in %s on line 4
<body><table></table><table></table></body>
== <table><tr><table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 28-32 in %s on line 4
<body><table><tbody><tr></tr></tbody></table><table></table></body>
== <form><table></select><table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 31-36 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 39-43 in %s on line 4
<body><form><table></table><table></table></form></body>
== <table><tr><td><table></table></td></tr></table>
<body><table><tbody><tr><td><table></table></td></tr></tbody></table></body>
== <table><caption><table></table></caption></table>
<body><table><caption><table></table></caption></table></body>
== <table><th></button><div><col>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 24-25 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 29-34 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error missing-element-in-open-elements-stack in Entity, line: 1, column: 42-44 in %s on line 4
<body><table><tbody><tr><th><div></div></th></tr></tbody><colgroup><col></colgroup></table></body>
== <table><tr><td><div><tr>

Warning: Dom\HTMLDocument::createFromString(): tree error missing-element-in-open-elements-stack in Entity, line: 1, column: 37-38 in %s on line 4
<body><table><tbody><tr><td><div></div></td></tr><tr></tr></tbody></table></body>
== <table><tr><td><p><td>
<body><table><tbody><tr><td><p></p></td><td></td></tr></tbody></table></body>
== <table><tr><td><span><caption>

Warning: Dom\HTMLDocument::createFromString(): tree error missing-element-in-open-elements-stack in Entity, line: 1, column: 38-44 in %s on line 4
<body><table><tbody><tr><td><span></span></td></tr></tbody><caption></caption></table></body>
== <table><caption><b></td></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 37-38 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-element-in-open-elements-stack in Entity, line: 1, column: 42-46 in %s on line 4
<body><table><caption><b></b></caption></table></body>
== <table><caption><b></caption></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-element-in-open-elements-stack in Entity, line: 1, column: 37-43 in %s on line 9
== <table><caption><b><tr></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-element-in-open-elements-stack in Entity, line: 1, column: 36-37 in %s on line 9
== <table><caption><b><col></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-element-in-open-elements-stack in Entity, line: 1, column: 36-38 in %s on line 9
== <table><caption><p></caption></table>
== <table><caption><p></table>
== <table><caption></table>
== <table><caption><div><td>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-element-in-open-elements-stack in Entity, line: 1, column: 38-39 in %s on line 9

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 38-39 in %s on line 9
