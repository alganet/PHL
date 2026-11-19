--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument's parse errors go to libxml_get_errors() under internal errors
--DESCRIPTION--
With libxml_use_internal_errors(true) the HTML5 parser's diagnostics are
queued rather than warned: each a LibXMLError of level 2 and code 1, at the
span's first column, filed under the source's name -- tokenizer errors
first, then tree errors -- and the last is libxml_get_last_error(). With
LIBXML_NOERROR nothing is recorded; with internal errors off they are
warnings and nothing is queued.
--FILE--
<?php
libxml_use_internal_errors(true);
Dom\HTMLDocument::createFromString("<>x</> <!doctype html>");
foreach (libxml_get_errors() as $e) {
    echo $e->level, " ", $e->code, " ", $e->line, ":", $e->column, " [", $e->file, "] ", $e->message, "\n";
}
$last = libxml_get_last_error();
echo "last: ", $last->message, "\n";
libxml_clear_errors();
echo "-- NOERROR\n";
Dom\HTMLDocument::createFromString("<p>x</div>", LIBXML_NOERROR);
var_dump(count(libxml_get_errors()), libxml_get_last_error());
echo "-- internal errors off\n";
libxml_use_internal_errors(false);
set_error_handler(function ($no, $str) { echo "warning: $str\n"; return true; });
Dom\HTMLDocument::createFromString("<p>x</div>");
var_dump(count(libxml_get_errors()), libxml_get_last_error());

--EXPECT--
2 1 1:2 [Entity] tokenizer error invalid-first-character-of-tag-name in Entity, line: 1, column: 2
2 1 1:6 [Entity] tokenizer error missing-end-tag-name in Entity, line: 1, column: 6
2 1 1:1 [Entity] tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 1-7
2 1 1:10 [Entity] tree error doctype-token-in-body-mode in Entity, line: 1, column: 10-16
last: tree error doctype-token-in-body-mode in Entity, line: 1, column: 10-16
-- NOERROR
int(0)
bool(false)
-- internal errors off
warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2
warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 7-9
int(0)
bool(false)
