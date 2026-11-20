--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A td or th written with no row open is an unexpected-token before its row is implied
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
foreach (["<table><td>a</td></table>", "<table><th>b</table>", "<table><tbody><td>c</table>", "<table><thead><th>d</table>", "<table><button><th><input>", "<table><tr><td>e</td><td>f</table>", "<table><caption>g</caption><td>h</table>", "<template><td>i</td></template>", "<table><template><td>j</template></table>", "<table><tr></tr><td>k</table>"] as $html) {
  echo "== $html\n";
  $d = Dom\HTMLDocument::createFromString("<!DOCTYPE html>" . $html);
  echo $d->saveHtml($d->body), "\n";
}
--EXPECTF--
== <table><td>a</td></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 24-25 in %s on line 4
<body><table><tbody><tr><td>a</td></tr></tbody></table></body>
== <table><th>b</table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 24-25 in %s on line 4
<body><table><tbody><tr><th>b</th></tr></tbody></table></body>
== <table><tbody><td>c</table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 31-32 in %s on line 4
<body><table><tbody><tr><td>c</td></tr></tbody></table></body>
== <table><thead><th>d</table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 31-32 in %s on line 4
<body><table><thead><tr><th>d</th></tr></thead></table></body>
== <table><button><th><input>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 32-33 in %s on line 4
<body><button></button><table><tbody><tr><th><input></th></tr></tbody></table></body>
== <table><tr><td>e</td><td>f</table>
<body><table><tbody><tr><td>e</td><td>f</td></tr></tbody></table></body>
== <table><caption>g</caption><td>h</table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 44-45 in %s on line 4
<body><table><caption>g</caption><tbody><tr><td>h</td></tr></tbody></table></body>
== <template><td>i</td></template>
<body></body>
== <table><template><td>j</template></table>
<body><table><template><td>j</td></template></table></body>
== <table><tr></tr><td>k</table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 33-34 in %s on line 4
<body><table><tbody><tr></tr><tr><td>k</td></tr></tbody></table></body>
