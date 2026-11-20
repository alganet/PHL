--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Table text with a non-space byte reports characters-in-table-text at the token that ends it
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
foreach (["<table>x</table>", "<table>  </table>", "<table>a b</table>", "<table><tr>z</tr></table>", "<table>x<tr><td>y</td></tr>w</table>", "<table><tbody> q </tbody></table>", "<table>x", "<table>x<!--c-->", "<table>x<!DOCTYPE z>", "<table>x<caption>c</caption>", "<table>\nx\n</table>", "<table>x</TABLE >", "<table>x<tr/>", "<table>x&amp;y</table>", "<table><template>t</template></table>", "<table>x<script>s</script></table>", "<table><colgroup>x</table>"] as $html) {
  echo "== ", addcslashes($html, "\n"), "\n";
  Dom\HTMLDocument::createFromString("<!DOCTYPE html>" . $html);
}
--EXPECTF--
== <table>x</table>

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 1, column: 26-30 in %s on line 4
== <table>  </table>
== <table>a b</table>

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 1, column: 28-32 in %s on line 4
== <table><tr>z</tr></table>

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 1, column: 30-31 in %s on line 4
== <table>x<tr><td>y</td></tr>w</table>

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 1, column: 25-26 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 1, column: 46-50 in %s on line 4
== <table><tbody> q </tbody></table>

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 1, column: 35-39 in %s on line 4
== <table>x
== <table>x<!--c-->

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 1, column: 28 in %s on line 4
== <table>x<!DOCTYPE z>

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 1, column: 26-32 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error doctype-token-in-table-mode in Entity, line: 1, column: 26-32 in %s on line 4
== <table>x<caption>c</caption>

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 1, column: 25-31 in %s on line 4
== <table>\nx\n</table>

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 3, column: 3-7 in %s on line 4
== <table>x</TABLE >

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 1, column: 26-30 in %s on line 4
== <table>x<tr/>

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 1, column: 25-26 in %s on line 4
== <table>x&amp;y</table>

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 1, column: 32-36 in %s on line 4
== <table><template>t</template></table>
== <table>x<script>s</script></table>

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 1, column: 25-30 in %s on line 4
== <table><colgroup>x</table>

Warning: Dom\HTMLDocument::createFromString(): tree error characters-in-table-text in Entity, line: 1, column: 36-40 in %s on line 4
