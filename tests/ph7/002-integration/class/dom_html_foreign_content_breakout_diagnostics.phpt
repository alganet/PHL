--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Foreign content reports a breakout tag and an end tag that does not name the current node
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
foreach (["<svg><li>", "<svg></form>", "<svg></div><b><button>", "<svg><g></g></svg>", "<svg><g></svg>", "<svg></p>", "<svg></br>", "<math><mi></mi><b>", "<svg><foreignObject><b></b></foreignObject></svg>", "<svg><desc></desc><font color=red>", "<svg><font>", "<svg><clipPath></clippath></svg>"] as $html) {
  echo "== $html\n";
  $d = Dom\HTMLDocument::createFromString("<!DOCTYPE html>" . $html);
  echo $d->saveHtml($d->body), "\n";
}
--EXPECTF--
== <svg><li>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 22-23 in %s on line 4
<body><svg></svg><li></li></body>
== <svg></form>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-element-in-open-elements-stack in Entity, line: 1, column: 23-26 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 23-26 in %s on line 4
<body><svg></svg></body>
== <svg></div><b><button>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-element-in-open-elements-stack in Entity, line: 1, column: 23-25 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 23-25 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 28 in %s on line 4
<body><svg></svg><b><button></button></b></body>
== <svg><g></g></svg>
<body><svg><g></g></svg></body>
== <svg><g></svg>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-element-in-open-elements-stack in Entity, line: 1, column: 26-28 in %s on line 4
<body><svg><g></g></svg></body>
== <svg></p>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 23 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 23 in %s on line 4
<body><svg></svg><p></p></body>
== <svg></br>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 23-24 in %s on line 4
<body><svg></svg><br></body>
== <math><mi></mi><b>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 32 in %s on line 4
<body><math><mi></mi></math><b></b></body>
== <svg><foreignObject><b></b></foreignObject></svg>
<body><svg><foreignObject><b></b></foreignObject></svg></body>
== <svg><desc></desc><font color=red>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 35-38 in %s on line 4
<body><svg><desc></desc></svg><font color="red"></font></body>
== <svg><font>
<body><svg><font></font></svg></body>
== <svg><clipPath></clippath></svg>
<body><svg><clipPath></clipPath></svg></body>
