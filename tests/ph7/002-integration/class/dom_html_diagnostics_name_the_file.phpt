--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument::createFromFile() names the file in its parse diagnostics
--DESCRIPTION--
php's HTML5 parse errors say where the source came from: `Entity` for
createFromString(), and for createFromFile() the path exactly as the caller
spelled it -- relative, `./`-prefixed or absolute -- not the resolved one.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phl-html5-name-' . getmypid();
@mkdir($dir);
file_put_contents("$dir/page.html", "<p>\n x</div>");
chdir($dir);
set_error_handler(function ($no, $str) use ($dir) {
    echo str_replace($dir, 'DIR', $str), "\n";
    return true;
});
foreach (["page.html", "./page.html", "$dir/page.html"] as $p) {
    Dom\HTMLDocument::createFromFile($p);
}
Dom\HTMLDocument::createFromString("<p>x</div>");
restore_error_handler();
unlink("$dir/page.html");
chdir(sys_get_temp_dir());
rmdir($dir);

--EXPECT--
Dom\HTMLDocument::createFromFile(): tree error unexpected-token-in-initial-mode in page.html, line: 1, column: 2
Dom\HTMLDocument::createFromFile(): tree error unexpected-closed-token in page.html, line: 2, column: 5-7
Dom\HTMLDocument::createFromFile(): tree error unexpected-token-in-initial-mode in ./page.html, line: 1, column: 2
Dom\HTMLDocument::createFromFile(): tree error unexpected-closed-token in ./page.html, line: 2, column: 5-7
Dom\HTMLDocument::createFromFile(): tree error unexpected-token-in-initial-mode in DIR/page.html, line: 1, column: 2
Dom\HTMLDocument::createFromFile(): tree error unexpected-closed-token in DIR/page.html, line: 2, column: 5-7
Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2
Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 7-9
