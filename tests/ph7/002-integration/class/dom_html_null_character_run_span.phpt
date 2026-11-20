--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A text run's null-character error spans the run, and the input's end silences it
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
foreach (["&#32;\0<? é", " <!--c--></p><head>\0</", "<!--c--> \0&#0;</1\f", "\0axy\t<-->", "a<\0\0<!doctype html>", "\t\0</><p> ", "  xy\0&#32;<html>", "\0&#0;&amp;a<", " \0x<p>", "<p>a\0b</p>", "<p>\0", "<table>\0<tr>", "<svg>\0<g>"] as $html) {
  echo "== ", addcslashes($html, "\0\t\f"), "\n";
  Dom\HTMLDocument::createFromString($html);
}
--EXPECTF--
== &#32;\000<? é

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 6 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-question-mark-instead-of-tag-name in Entity, line: 1, column: 8 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 1-5 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error null-character in Entity, line: 1, column: 1-5 in %s on line 4
==  <!--c--></p><head>\000</

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 20 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 12 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 12 in %s on line 4
== <!--c--> \000&#0;</1\f

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 10 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error null-character-reference in Entity, line: 1, column: 12 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error invalid-first-character-of-tag-name in Entity, line: 1, column: 17 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 9-13 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error null-character in Entity, line: 1, column: 9-13 in %s on line 4
== \000axy\t<-->

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 1 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error invalid-first-character-of-tag-name in Entity, line: 1, column: 7 in %s on line 4
== a<\000\000<!doctype html>

Warning: Dom\HTMLDocument::createFromString(): tokenizer error invalid-first-character-of-tag-name in Entity, line: 1, column: 3 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 3 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 4 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 1-4 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error null-character in Entity, line: 1, column: 1-4 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error doctype-token-in-body-mode in Entity, line: 1, column: 7-13 in %s on line 4
== \t\000</><p> 

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 2 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error missing-end-tag-name in Entity, line: 1, column: 5 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 1-4 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error null-character in Entity, line: 1, column: 1-4 in %s on line 4
==   xy\000&#32;<html>

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 5 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 1-8 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error null-character in Entity, line: 1, column: 1-8 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 12-15 in %s on line 4
== \000&#0;&amp;a<

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 1 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error null-character-reference in Entity, line: 1, column: 3 in %s on line 4
==  \000x<p>

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 2 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 1-2 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error null-character in Entity, line: 1, column: 1-2 in %s on line 4
== <p>a\000b</p>

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 5 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error null-character in Entity, line: 1, column: 4-6 in %s on line 4
== <p>\000

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 4 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2 in %s on line 4
== <table>\000<tr>

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 8 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-6 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error null-character in Entity, line: 1, column: 8 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error null-character in Entity, line: 1, column: 8 in %s on line 4
== <svg>\000<g>

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 6 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-4 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error null-character in Entity, line: 1, column: 6 in %s on line 4
