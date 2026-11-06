--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
finfo's markup rows: SVG only at the start or after an XML declaration, doctypes and HTML tags searched in the first 4096 bytes, in libmagic's ranking
--SKIPIF--
<?php
/* a capability guard: CI's Windows php is built without ext/fileinfo */
if (!extension_loaded('fileinfo')) {
    die("skip this php has no ext/fileinfo\n");
}
--FILE--
<?php
$f = new finfo();
$m = new finfo(FILEINFO_MIME_TYPE);
$pad = fn($n) => str_repeat('x', $n);
$cases = [
    // SVG: <svg opening the text, or searched for after <?xml version=
    'svg at 0'          => "<svg xmlns=\"x\"/>\n",
    'svg after space'   => "  <svg/>\n",
    'svg mid-text'      => "hello <svg/>\n",
    'xml then svg'      => "<?xml version='1.0'?>\n<!-- <svg -->\n<root/>\n",
    'svg at 4115'       => "<?xml version=\"1.0\"?>\n" . $pad(4093) . "<svg/>\n",
    'svg at 4116'       => "<?xml version=\"1.0\"?>\n" . $pad(4094) . "<svg/>\n",
    'xml no version'    => "<?xml?>\n<svg/>\n",
    // XML: the three bytes after version=", whatever they are
    'xml 1.1'           => "<?xml version=\"1.1\"?>\n<a/>\n",
    'xml odd version'   => "<?xml version=\"1\"?>\n<a/>\n",
    'xml two spaces'    => "<?xml  version=\"1.0\"?>\n<a/>\n",
    // doctypes: svg anywhere outranks everything, html is HTML, any other is SGML
    'doctype svg'       => "#!/bin/sh\n<!DOCTYPE\tsvg>\n",
    'doctype svg late'  => "<?php ?>\n" . $pad(4000) . "<!doctype SVG>\n",
    'doctype html'      => "text <!DOCTYPE  html>\n",
    'doctype other'     => "<!DOCTYPE foo>\n",
    'doctype glued'     => "<!DOCTYPEhtml>\n",
    // HTML: tags searched in the first 4096 bytes, the name ending there
    'title mid-text'    => "hello <TITLE>x\n",
    'head in heredoc'   => "\$h = <<<HEADER\nx\nHEADER;\n",
    'table attr'        => "x <table border=1>\n",
    'a href'            => "see <a href=\"x\">\n",
    'body tag'          => "x <body>\n",
    'title too far'     => str_repeat("x\n", 2100) . "<title>\n",
    // ranking: mail and JSON before the HTML search, CSV and the diffs after
    'mail with html'    => "From: a\n\n<html>\n",
    'json with html'    => "{\"a\": \"<html>\"}\n",
    'csv with html'     => "a,b\n<html>,c\n1,2\n",
    'diff with html'    => "--- a\n+++ b\n<html>\n",
];
foreach ($cases as $k => $b) {
    echo str_pad($k, 17), ': ', preg_replace('/ \(\d+\)/', ' (N)', $f->buffer($b)), ' | ', $m->buffer($b), "\n";
}
?>
--EXPECT--
svg at 0         : SVG Scalable Vector Graphics image, ASCII text | image/svg+xml
svg after space  : ASCII text | text/plain
svg mid-text     : ASCII text | text/plain
xml then svg     : SVG Scalable Vector Graphics image, ASCII text | image/svg+xml
svg at 4115      : SVG Scalable Vector Graphics image, ASCII text, with very long lines (N) | image/svg+xml
svg at 4116      : XML 1.0 document, ASCII text, with very long lines (N) | text/xml
xml no version   : XML document, ASCII text | text/xml
xml 1.1          : XML 1.1 document, ASCII text | text/xml
xml odd version  : XML 1"? document, ASCII text | text/xml
xml two spaces   : XML document, ASCII text | text/xml
doctype svg      : SVG XML document | image/svg+xml
doctype svg late : SVG XML document | image/svg+xml
doctype html     : HTML document, ASCII text | text/html
doctype other    : exported SGML document, ASCII text | text/plain
doctype glued    : exported SGML document, ASCII text | text/plain
title mid-text   : HTML document, ASCII text | text/html
head in heredoc  : ASCII text | text/plain
table attr       : HTML document, ASCII text | text/html
a href           : HTML document, ASCII text | text/html
body tag         : ASCII text | text/plain
title too far    : ASCII text | text/plain
mail with html   : news or mail, ASCII text | message/rfc822
json with html   : JSON text data | application/json
csv with html    : HTML document, ASCII text | text/html
diff with html   : HTML document, ASCII text | text/html
