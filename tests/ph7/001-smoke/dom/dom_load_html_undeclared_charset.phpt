--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
loadHTML() of a document that declares no charset reads its bytes as php's parse sequence does (ISO-8859-1 under libxml 2.9) -- the same reading on every libxml version -- and a declared one, a BOM or an XML declaration still decides
--EXTENSIONS--
dom
--FILE--
<?php
$probe = function (DOMDocument $d) {
    $p = $d->getElementsByTagName('p')->item(0);
    echo bin2hex($p->textContent), ' ', var_export($d->documentURI, true), "\n";
};
foreach ([
    '<p>' . "\u{E9}" . '</p>',
    '<p>' . "\xE9" . '</p>',
    '<html><head><meta charset="utf-8"></head><body><p>' . "\u{E9}" . '</p></body></html>',
    '<html><head><meta http-equiv="Content-Type" content="text/html; charset=utf-8"></head><body><p>' . "\u{E9}" . '</p></body></html>',
    '<?xml encoding="utf-8"?><p>' . "\u{E9}" . '</p>',
    "\xEF\xBB\xBF<p>\u{E9}</p>",
] as $src) {
    echo "-- ", bin2hex($src), "\n";
    foreach ([0, LIBXML_HTML_NOIMPLIED | LIBXML_HTML_NODEFDTD] as $opts) {
        $d = new DOMDocument;
        @$d->loadHTML($src, $opts);
        $probe($d);
    }
}
echo "-- a file\n";
$f = sys_get_temp_dir() . '/phl_load_html_charset_' . getmypid() . '.html';
file_put_contents($f, "<p>\u{E9}</p>");
$d = new DOMDocument;
@$d->loadHTMLFile($f);
echo bin2hex($d->getElementsByTagName('p')->item(0)->textContent), ' ', $d->documentURI === $f ? 'URI is the path' : var_export($d->documentURI, true), "\n";
unlink($f);
--EXPECT--
-- 3c703ec3a93c2f703e
c383c2a9 NULL
c383c2a9 NULL
-- 3c703ee93c2f703e
c3a9 NULL
c3a9 NULL
-- 3c68746d6c3e3c686561643e3c6d65746120636861727365743d227574662d38223e3c2f686561643e3c626f64793e3c703ec3a93c2f703e3c2f626f64793e3c2f68746d6c3e
c3a9 NULL
c3a9 NULL
-- 3c68746d6c3e3c686561643e3c6d65746120687474702d65717569763d22436f6e74656e742d547970652220636f6e74656e743d22746578742f68746d6c3b20636861727365743d7574662d38223e3c2f686561643e3c626f64793e3c703ec3a93c2f703e3c2f626f64793e3c2f68746d6c3e
c3a9 NULL
c3a9 NULL
-- 3c3f786d6c20656e636f64696e673d227574662d38223f3e3c703ec3a93c2f703e
c3a9 NULL
c3a9 NULL
-- efbbbf3c703ec3a93c2f703e
c3a9 NULL
c3a9 NULL
-- a file
c383c2a9 URI is the path
