--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A </colgroup> closes its column group while fostered content is open above the table
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
foreach ([" <table><div><colgroup></colgroup><!--c--><colgroup>", "<table>\0<colgroup></colgroup> ", "<table><b><colgroup><col></colgroup><tr><td>x</table>", "<table><div><colgroup></td></table>"] as $html) {
  echo "== ", addcslashes($html, "\0"), "\n";
  $d = Dom\HTMLDocument::createFromString("<!DOCTYPE html>" . $html);
  echo $d->saveHtml($d->body), "\n";
}
--EXPECTF--
==  <table><div><colgroup></colgroup><!--c--><colgroup>
<body><div></div><table><colgroup></colgroup><!--c--><colgroup></colgroup></table></body>
== <table>\000<colgroup></colgroup> 

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 23 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error null-character in Entity, line: 1, column: 23 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error null-character in Entity, line: 1, column: 23 in %s on line 4
<body><table><colgroup></colgroup> </table></body>
== <table><b><colgroup><col></colgroup><tr><td>x</table>
<body><b></b><table><colgroup><col></colgroup><tbody><tr><td>x</td></tr></tbody></table></body>
== <table><div><colgroup></td></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 40-41 in %s on line 4
<body><div></div><table><colgroup></colgroup></table></body>
