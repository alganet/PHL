--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
HTML diagnostics count columns in code points after a multi-byte character
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
foreach (["<?é?<head>", "é<!doctype html>&#0;<b<html>", "&#32;<!--c-->é?\0é", "<p>日本語</x>", "<div title=\"é\"></div x>", "éé<table>x</table>", "<svg>ü</p>", "€<!--c--><html a=b>"] as $html) {
  echo "== ", addcslashes($html, "\0"), "\n";
  Dom\HTMLDocument::createFromString($html);
}
--EXPECTF--
== <?é?<head>

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-question-mark-instead-of-tag-name in Entity, line: 1, column: 2 in %s on line 4
== é<!doctype html>&#0;<b<html>

Warning: Dom\HTMLDocument::createFromString(): tokenizer error null-character-reference in Entity, line: 1, column: 18 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 1-2 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error doctype-token-in-body-mode in Entity, line: 1, column: 4-10 in %s on line 4
== &#32;<!--c-->é?\000é

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 16 in %s on line 4
== <p>日本語</x>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 9 in %s on line 4
== <div title="é"></div x>

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-attributes in Entity, line: 1, column: 22 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-4 in %s on line 4
== éé<table>x</table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 1-4 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 1, column: 13-17 in %s on line 4
== <svg>ü</p>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-4 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 9 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 9 in %s on line 4
== €<!--c--><html a=b>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 1-3 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 11-14 in %s on line 4
