--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The table modes report the end tags they ignore, and a fostered end tag reports as in the body
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
foreach (["<table></td></table>", "<table></body></table>", "<table></caption></table>", "<table></col></table>", "<table></colgroup></table>", "<table></html></table>", "<table></tbody></table>", "<table></tfoot></table>", "<table></th></table>", "<table></thead></table>", "<table></tr></table>", "<table><input type=hidden></table>", "<table><input type=HIDDEN></table>", "<table><tbody></td></tbody></table>", "<table><tr></td></tr></table>", "<table><tr></table>", "<table></p></table>", "<table><form></table>", "</p>", "<div></p></div>", "<table><tbody><tr></tbody></table>", "<table><tbody></thead></tbody></table>", "<table><tr></thead></tr></table>", "<table><tr></tbody></table>", "<table><caption></td></caption></table>", "<table><tr><td></tr></table>", "<table><colgroup></td></table>"] as $html) {
  echo "== $html\n";
  Dom\HTMLDocument::createFromString("<!DOCTYPE html>" . $html);
}
foreach (["<table><input type=HIDDEN><tr><td>c</table>", "<table><input type=HiDdEn></table>", "<input type=HIDDEN><frameset>", "<input type=hidden><frameset>", "<input type=text><frameset>", "<table><colgroup></td><tr><td>z</table>"] as $html) {
  $d = Dom\HTMLDocument::createFromString("<!DOCTYPE html>" . $html, LIBXML_NOERROR);
  echo "$html => ", $d->saveHtml($d->documentElement), "\n";
}
--EXPECTF--
== <table></td></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 25-26 in %s on line 4
== <table></body></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 25-28 in %s on line 4
== <table></caption></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 25-31 in %s on line 4
== <table></col></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 25-27 in %s on line 4
== <table></colgroup></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 25-32 in %s on line 4
== <table></html></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 25-28 in %s on line 4
== <table></tbody></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 25-29 in %s on line 4
== <table></tfoot></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 25-29 in %s on line 4
== <table></th></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 25-26 in %s on line 4
== <table></thead></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 25-29 in %s on line 4
== <table></tr></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 25-26 in %s on line 4
== <table><input type=hidden></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 24-28 in %s on line 4
== <table><input type=HIDDEN></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 24-28 in %s on line 4
== <table><tbody></td></tbody></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 32-33 in %s on line 4
== <table><tr></td></tr></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 29-30 in %s on line 4
== <table><tr></table>
== <table></p></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 25 in %s on line 4
== <table><form></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 24-27 in %s on line 4
== </p>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18 in %s on line 4
== <div></p></div>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 23 in %s on line 4
== <table><tbody><tr></tbody></table>
== <table><tbody></thead></tbody></table>

Warning: Dom\HTMLDocument::createFromString(): tree error missing-element-in-scope in Entity, line: 1, column: 32-36 in %s on line 4
== <table><tr></thead></tr></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 29-33 in %s on line 4
== <table><tr></tbody></table>
== <table><caption></td></caption></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 34-35 in %s on line 4
== <table><tr><td></tr></table>
== <table><colgroup></td></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 35-36 in %s on line 4
<table><input type=HIDDEN><tr><td>c</table> => <html><head></head><body><table><input type="HIDDEN"><tbody><tr><td>c</td></tr></tbody></table></body></html>
<table><input type=HiDdEn></table> => <html><head></head><body><table><input type="HiDdEn"></table></body></html>
<input type=HIDDEN><frameset> => <html><head></head><body><input type="HIDDEN"></body></html>
<input type=hidden><frameset> => <html><head></head><frameset></frameset></html>
<input type=text><frameset> => <html><head></head><body><input type="text"></body></html>
<table><colgroup></td><tr><td>z</table> => <html><head></head><body><table><colgroup></colgroup><tbody><tr><td>z</td></tr></tbody></table></body></html>
