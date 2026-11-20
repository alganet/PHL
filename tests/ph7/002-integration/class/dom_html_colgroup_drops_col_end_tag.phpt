--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A column group drops a </col> with an unexpected-closed-token
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
foreach (["<table><col></col></table>", "<table><colgroup></col></colgroup></table>", "<table><colgroup><col></col><col></table>", "\0<table><table><col></col>x", "</col>", "<table></col></table>", "<template><col></col></template>"] as $html) {
  echo "== ", addcslashes($html, "\0"), "\n";
  $d = Dom\HTMLDocument::createFromString("<!DOCTYPE html>" . $html);
  echo $d->saveHtml($d->body), "\n";
}
--EXPECTF--
== <table><col></col></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 30-32 in %s on line 4
<body><table><colgroup><col></colgroup></table></body>
== <table><colgroup></col></colgroup></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 35-37 in %s on line 4
<body><table><colgroup></colgroup></table></body>
== <table><colgroup><col></col><col></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 40-42 in %s on line 4
<body><table><colgroup><col><col></colgroup></table></body>
== \000<table><table><col></col>x

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 16 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error null-character in Entity, line: 1, column: 16 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 25-29 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 38-40 in %s on line 4
<body><table></table>x<table><colgroup><col></colgroup></table></body>
== </col>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18-20 in %s on line 4
<body></body>
== <table></col></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 25-27 in %s on line 4
<body><table></table></body>
== <template><col></col></template>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 33-35 in %s on line 4
<body></body>
